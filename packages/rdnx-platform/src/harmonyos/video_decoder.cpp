#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <multimedia/player_framework/native_avbuffer.h>
#include <multimedia/player_framework/native_avcapability.h>
#include <multimedia/player_framework/native_avcodec_videodecoder.h>
#include <multimedia/player_framework/native_avdemuxer.h>
#include <multimedia/player_framework/native_avsource.h>
#include <native_buffer/buffer_common.h>
#include <native_buffer/native_buffer.h>
#include <native_image/native_image.h>
#include <native_window/external_window.h>
#include <poll.h>
#include <unistd.h>

#include <dnx/video_decoder.h>
#include "common/video_planes.h"

namespace dnx::platform {
namespace {
using Format = std::unique_ptr<OH_AVFormat, decltype(&OH_AVFormat_Destroy)>;

void check(OH_AVErrCode result, const char *message) {
  if (result != AV_ERR_OK) {
    throw std::runtime_error(message);
  }
}

int readInt(OH_AVFormat *format, const char *key, int fallback = 0) {
  int32_t result = fallback;
  OH_AVFormat_GetIntValue(format, key, &result);
  return result;
}

struct OpenFile {
  int fd = -1;

  ~OpenFile() {
    if (fd >= 0) {
      close(fd);
    }
  }
};

struct SurfaceState {
  std::mutex mutex;
  std::condition_variable ready;
  std::mutex releaseMutex;
  std::vector<OHNativeWindowBuffer *> pendingReleases;
  bool detached = false;
  OH_NativeImage *image = nullptr;
  OHNativeWindow *window = nullptr;
  int availableFrames = 0;

  ~SurfaceState() {
    flushPendingReleases();
    if (image) {
      OH_NativeImage_UnsetOnFrameAvailableListener(image);
      OH_NativeImage_Destroy(&image);
    }
  }

  void flushPendingReleases() {
    std::vector<OHNativeWindowBuffer *> batch;
    {
      std::lock_guard lock(releaseMutex);
      batch.swap(pendingReleases);
    }
    if (batch.empty()) {
      return;
    }
    std::lock_guard lock(mutex);
    for (auto *buffer : batch) {
      if (image) {
        OH_NativeImage_ReleaseNativeWindowBuffer(image, buffer, -1);
      }
      OH_NativeWindow_NativeObjectUnreference(buffer);
    }
  }

  void detachAndDrain() {
    std::vector<OHNativeWindowBuffer *> batch;
    {
      std::lock_guard lock(releaseMutex);
      detached = true;
      batch.swap(pendingReleases);
    }
    std::lock_guard lock(mutex);
    if (image) {
      OH_NativeImage_UnsetOnFrameAvailableListener(image);
    }
    for (auto *buffer : batch) {
      if (image) {
        OH_NativeImage_ReleaseNativeWindowBuffer(image, buffer, -1);
      }
      OH_NativeWindow_NativeObjectUnreference(buffer);
    }
    drainLocked();
  }

  void drainLocked() {
    if (!image) {
      return;
    }
    OHNativeWindowBuffer *nwb = nullptr;
    int fenceFd = -1;
    while (OH_NativeImage_AcquireNativeWindowBuffer(image, &nwb, &fenceFd) ==
           0) {
      if (fenceFd >= 0) {
        close(fenceFd);
      }
      if (nwb) {
        OH_NativeImage_ReleaseNativeWindowBuffer(image, nwb, -1);
      }
      nwb = nullptr;
      fenceFd = -1;
    }
    availableFrames = 0;
  }
};

struct SurfaceBufferLease {
  std::shared_ptr<SurfaceState> surface;
  OHNativeWindowBuffer *buffer = nullptr;

  SurfaceBufferLease(std::shared_ptr<SurfaceState> s, OHNativeWindowBuffer *b)
      : surface(std::move(s)), buffer(b) {}
  SurfaceBufferLease(const SurfaceBufferLease &) = delete;
  SurfaceBufferLease &operator=(const SurfaceBufferLease &) = delete;

  ~SurfaceBufferLease() {
    if (!surface || !buffer) {
      return;
    }
    {
      std::lock_guard lock(surface->releaseMutex);
      if (!surface->detached) {
        // Defer synchronous BufferQueue Binder IPC to the decoder worker so
        // SDL_main never blocks waiting on av_codec_service.
        surface->pendingReleases.push_back(buffer);
        return;
      }
    }
    std::lock_guard lock(surface->mutex);
    if (surface->image) {
      OH_NativeImage_ReleaseNativeWindowBuffer(surface->image, buffer, -1);
    }
    OH_NativeWindow_NativeObjectUnreference(buffer);
  }
};

class HarmonyVideo final : public VideoDecoder {
public:
  HarmonyVideo(const std::filesystem::path &path, VideoFormat preferred) {
    file_.fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);

    if (file_.fd < 0) {
      throw std::runtime_error("Could not open the HarmonyOS BGA video");
    }

    source_.reset(
        OH_AVSource_CreateWithFD(file_.fd, 0, lseek(file_.fd, 0, SEEK_END)));

    if (!source_) {
      throw std::runtime_error("Could not open BGA video source");
    }

    const Format sourceFormat(OH_AVSource_GetSourceFormat(source_.get()),
                              OH_AVFormat_Destroy);

    if (!sourceFormat) {
      throw std::runtime_error("Could not read BGA video format");
    }

    int64_t length = 0;
    OH_AVFormat_GetLongValue(sourceFormat.get(), OH_MD_KEY_DURATION, &length);
    duration_ = length / timeUnits;
    demuxer_.reset(OH_AVDemuxer_CreateWithSource(source_.get()));

    if (!demuxer_) {
      throw std::runtime_error("Could not create BGA demuxer");
    }

    for (int index = 0;
         index < readInt(sourceFormat.get(), OH_MD_KEY_TRACK_COUNT); ++index) {
      const Format track(OH_AVSource_GetTrackFormat(source_.get(), index),
                         OH_AVFormat_Destroy);
      const char *mime = nullptr;
      if (!track ||
          !OH_AVFormat_GetStringValue(track.get(), OH_MD_KEY_CODEC_MIME,
                                      &mime) ||
          !std::string_view(mime).starts_with("video/")) {
        continue;
      }
      auto *capability =
          OH_AVCodec_GetCapabilityByCategory(mime, false, HARDWARE);
      const char *name =
          capability ? OH_AVCapability_GetName(capability) : nullptr;
      if (!name) {
        continue;
      }
      width_ = readInt(track.get(), OH_MD_KEY_WIDTH);
      height_ = readInt(track.get(), OH_MD_KEY_HEIGHT);
      videoTrack_ = index;
      check(OH_AVDemuxer_SelectTrackByID(demuxer_.get(), videoTrack_),
            "Select the BGA video track");
      decoder_.reset(OH_VideoDecoder_CreateByName(name));
      if (!decoder_) {
        break;
      }
      check(OH_VideoDecoder_RegisterCallback(
                decoder_.get(), {onError, onFormat, onInput, onOutput}, this),
            "Register the HarmonyOS video callbacks");

      std::shared_ptr<SurfaceState> candidateSurface;
      if (preferred == VideoFormat::External) {
        candidateSurface = createConsumerSurface();
      }

      if (candidateSurface) {
        check(OH_VideoDecoder_Configure(decoder_.get(), track.get()),
              "Configure the HarmonyOS video decoder");
        if (OH_VideoDecoder_SetSurface(decoder_.get(),
                                       candidateSurface->window) == AV_ERR_OK) {
          surface_ = std::move(candidateSurface);
        } else {
          // Fall back to buffer mode if the decoder rejects surface output.
          OH_VideoDecoder_Reset(decoder_.get());
          check(
              OH_VideoDecoder_RegisterCallback(
                  decoder_.get(), {onError, onFormat, onInput, onOutput}, this),
              "Register the HarmonyOS video callbacks");
          OH_AVFormat_SetIntValue(track.get(), OH_MD_KEY_PIXEL_FORMAT,
                                  AV_PIXEL_FORMAT_NV12);
          check(OH_VideoDecoder_Configure(decoder_.get(), track.get()),
                "Configure the HarmonyOS video decoder");
        }
      } else {
        OH_AVFormat_SetIntValue(track.get(), OH_MD_KEY_PIXEL_FORMAT,
                                AV_PIXEL_FORMAT_NV12);
        check(OH_VideoDecoder_Configure(decoder_.get(), track.get()),
              "Configure the HarmonyOS video decoder");
      }

      check(OH_VideoDecoder_Prepare(decoder_.get()),
            "Prepare the HarmonyOS video decoder");
      check(OH_VideoDecoder_Start(decoder_.get()),
            "Start the HarmonyOS video decoder");
      return;
    }
    throw std::runtime_error("No usable video track in the BGA");
  }

  ~HarmonyVideo() override {
    // Destroy the decoder first so no producer callbacks or surface writes can
    // race with draining the consumer surface. Live frozen textures keep
    // SurfaceState alive via SurfaceBufferLease until released by Vulkan.
    decoder_.reset();
    if (surface_) {
      surface_->detachAndDrain();
    }
  }

  double duration() const override { return duration_; }

  void seek(double seconds) override {
    check(OH_VideoDecoder_Flush(decoder_.get()),
          "Flush HarmonyOS video buffers");
    {
      std::lock_guard lock(mutex_);
      input_.clear();
      output_.clear();
      inputEnded_ = outputEnded_ = false;
    }
    if (surface_) {
      surface_->flushPendingReleases();
      std::lock_guard lock(surface_->mutex);
      surface_->drainLocked();
    }
    check(OH_AVDemuxer_SeekToTime(demuxer_.get(),
                                  static_cast<int64_t>(seconds * 1000),
                                  SEEK_MODE_PREVIOUS_SYNC),
          "Seek BGA video");
    check(OH_VideoDecoder_Start(decoder_.get()),
          "Restart the HarmonyOS video decoder");
  }

  VideoRead read(VideoFrame &frame, VideoFrameRange range) override {
    while (!outputEnded_) {
      if (surface_) {
        surface_->flushPendingReleases();
      }
      Buffer buffer{};
      bool isOutput;
      {
        std::unique_lock lock(mutex_);

        if (!ready_.wait_for(lock, std::chrono::seconds(1), [&] {
              return failed_ || !output_.empty() ||
                     (!inputEnded_ && !input_.empty());
            })) {
          throw std::runtime_error("HarmonyOS BGA decode timed out");
        }

        if (failed_) {
          throw std::runtime_error("HarmonyOS BGA hardware decode failed");
        }

        isOutput = !output_.empty();
        auto &queue = isOutput ? output_ : input_;
        buffer = queue.front();
        queue.pop_front();
      }

      if (!isOutput) {
        check(OH_AVDemuxer_ReadSampleBuffer(demuxer_.get(), videoTrack_,
                                            buffer.data),
              "Read a HarmonyOS video sample");
        OH_AVCodecBufferAttr attr{};
        check(OH_AVBuffer_GetBufferAttr(buffer.data, &attr),
              "Read video input timestamps");
        inputEnded_ = (attr.flags & AVCODEC_BUFFER_FLAGS_EOS) != 0;
        check(OH_VideoDecoder_PushInputBuffer(decoder_.get(), buffer.index),
              "Queue a HarmonyOS video sample");
      } else if (surface_) {
        if (const auto result = readSurface(frame, range, buffer)) {
          return *result;
        }
      } else {
        std::optional<VideoRead> result;
        try {
          result = copy(frame, range, buffer);
        } catch (...) {
          OH_VideoDecoder_FreeOutputBuffer(decoder_.get(), buffer.index);
          throw;
        }
        check(OH_VideoDecoder_FreeOutputBuffer(decoder_.get(), buffer.index),
              "Release the HarmonyOS video frame");
        if (result) {
          return *result;
        }
      }
    }

    return VideoRead::End;
  }

private:
  struct Layout {
    VideoFormat format = VideoFormat::Unknown;
    int stride = 0, rows = 0;
    int left = 0, top = 0;
    int width = 0, height = 0;
  };

  struct Buffer {
    uint32_t index;
    OH_AVBuffer *data;
    Layout layout{};
  };

  static void onFrameAvailable(void *context) {
    auto &surface = *static_cast<SurfaceState *>(context);
    {
      std::lock_guard lock(surface.mutex);
      ++surface.availableFrames;
    }
    surface.ready.notify_one();
  }

  std::shared_ptr<SurfaceState> createConsumerSurface() const {
    auto state = std::make_shared<SurfaceState>();
    state->image = OH_ConsumerSurface_Create();
    if (!state->image) {
      return nullptr;
    }
    OH_ConsumerSurface_SetDefaultUsage(state->image,
                                       NATIVEBUFFER_USAGE_HW_TEXTURE |
                                           NATIVEBUFFER_USAGE_MEM_DMA);
    if (width_ > 0 && height_ > 0) {
      OH_ConsumerSurface_SetDefaultSize(state->image, width_, height_);
    }
    OH_OnFrameAvailableListener listener{state.get(), onFrameAvailable};
    if (OH_NativeImage_SetOnFrameAvailableListener(state->image, listener) !=
        0) {
      return nullptr;
    }
    state->window = OH_NativeImage_AcquireNativeWindow(state->image);
    if (!state->window) {
      return nullptr;
    }
    return state;
  }

  Layout outputLayout(OH_AVFormat *format) const {
    const auto nativeFormat =
        readInt(format, OH_MD_KEY_VIDEO_NATIVE_BUFFER_FORMAT, -1);
    const auto pixelFormat = readInt(format, OH_MD_KEY_PIXEL_FORMAT, -1);
    VideoFormat decodedFormat = VideoFormat::Unknown;
    if (nativeFormat == NATIVEBUFFER_PIXEL_FMT_YCBCR_P010) {
      decodedFormat = VideoFormat::P010;
    } else if (nativeFormat == NATIVEBUFFER_PIXEL_FMT_YCBCR_420_SP ||
               (nativeFormat < 0 && pixelFormat == AV_PIXEL_FORMAT_NV12)) {
      decodedFormat = VideoFormat::NV12;
    }
    const int left = readInt(format, OH_MD_KEY_VIDEO_CROP_LEFT);
    const int top = readInt(format, OH_MD_KEY_VIDEO_CROP_TOP);
    return {decodedFormat,
            readInt(format, OH_MD_KEY_VIDEO_STRIDE),
            readInt(format, OH_MD_KEY_VIDEO_SLICE_HEIGHT),
            left,
            top,
            readInt(format, OH_MD_KEY_VIDEO_PIC_WIDTH,
                    readInt(format, OH_MD_KEY_WIDTH, width_)),
            readInt(format, OH_MD_KEY_VIDEO_PIC_HEIGHT,
                    readInt(format, OH_MD_KEY_HEIGHT, height_))};
  }

  static void onError(OH_AVCodec *, int32_t, void *user) {
    auto &self = *static_cast<HarmonyVideo *>(user);
    std::lock_guard lock(self.mutex_);
    self.failed_ = true;
    self.ready_.notify_one();
  }

  static void onFormat(OH_AVCodec *, OH_AVFormat *format, void *user) {
    auto &self = *static_cast<HarmonyVideo *>(user);
    std::lock_guard lock(self.mutex_);
    self.layout_ = self.outputLayout(format);
  }

  static void onInput(OH_AVCodec *, uint32_t index, OH_AVBuffer *data,
                      void *user) {
    auto &self = *static_cast<HarmonyVideo *>(user);
    std::lock_guard lock(self.mutex_);
    self.input_.push_back({index, data});
    self.ready_.notify_one();
  }

  static void onOutput(OH_AVCodec *, uint32_t index, OH_AVBuffer *data,
                       void *user) {
    auto &self = *static_cast<HarmonyVideo *>(user);
    std::lock_guard lock(self.mutex_);
    self.output_.push_back({index, data, self.layout_});
    self.ready_.notify_one();
  }

  std::optional<VideoRead> readSurface(VideoFrame &frame, VideoFrameRange range,
                                       const Buffer &buffer) {
    OH_AVCodecBufferAttr attr{};
    check(OH_AVBuffer_GetBufferAttr(buffer.data, &attr),
          "Read video output timestamps");
    const bool eos = (attr.flags & AVCODEC_BUFFER_FLAGS_EOS) != 0;
    outputEnded_ = eos;

    if (eos || (attr.flags & AVCODEC_BUFFER_FLAGS_CODEC_DATA)) {
      check(OH_VideoDecoder_FreeOutputBuffer(decoder_.get(), buffer.index),
            "Release the HarmonyOS video frame");
      return eos ? std::optional(VideoRead::End) : std::nullopt;
    }

    frame.seconds = attr.pts / timeUnits;

    if (!range.has(frame.seconds)) {
      check(OH_VideoDecoder_FreeOutputBuffer(decoder_.get(), buffer.index),
            "Drop an out-of-range HarmonyOS video frame");
      return VideoRead::Discarded;
    }

    surface_->flushPendingReleases();
    check(OH_VideoDecoder_RenderOutputBuffer(decoder_.get(), buffer.index),
          "Render the HarmonyOS video frame to surface");

    OHNativeWindowBuffer *nwb = nullptr;
    int fenceFd = -1;
    {
      std::unique_lock lock(surface_->mutex);
      const auto deadline =
          std::chrono::steady_clock::now() + std::chrono::seconds(1);
      while (OH_NativeImage_AcquireNativeWindowBuffer(surface_->image, &nwb,
                                                      &fenceFd) != 0) {
        surface_->availableFrames = 0;
        if (!surface_->ready.wait_until(lock, deadline, [&] {
              return surface_->availableFrames > 0;
            })) {
          if (OH_NativeImage_AcquireNativeWindowBuffer(surface_->image, &nwb,
                                                       &fenceFd) == 0) {
            break;
          }
          throw std::runtime_error(
              "Timed out waiting for HarmonyOS BGA surface buffer");
        }
      }
      surface_->availableFrames = 0;
    }

    if (fenceFd >= 0) {
      pollfd pfd{fenceFd, POLLIN, 0};
      poll(&pfd, 1, 500);
      close(fenceFd);
    }

    if (!nwb) {
      throw std::runtime_error("Acquired empty HarmonyOS BGA surface buffer");
    }

    OH_NativeWindow_NativeObjectReference(nwb);
    auto lease = std::make_shared<SurfaceBufferLease>(surface_, nwb);

    OH_NativeBuffer *nativeBuffer = nullptr;
    if (OH_NativeBuffer_FromNativeWindowBuffer(nwb, &nativeBuffer) != 0 ||
        !nativeBuffer) {
      throw std::runtime_error(
          "Could not obtain OH_NativeBuffer from HarmonyOS video surface");
    }

    auto layout = buffer.layout;
    if (layout.width <= 0 || layout.height <= 0) {
      const Format format(OH_VideoDecoder_GetOutputDescription(decoder_.get()),
                          OH_AVFormat_Destroy);
      if (format) {
        layout = outputLayout(format.get());
      }
    }
    const int displayWidth = layout.width > 0 ? layout.width : width_;
    const int displayHeight = layout.height > 0 ? layout.height : height_;

    if (!frame.attachExternalBuffer(nativeBuffer, displayWidth, displayHeight,
                                    std::move(lease))) {
      throw std::runtime_error(
          "Video frame does not accept HarmonyOS external buffers");
    }
    return VideoRead::Frame;
  }

  std::optional<VideoRead> copy(VideoFrame &frame, VideoFrameRange range,
                                const Buffer &buffer) {
    OH_AVCodecBufferAttr attr{};
    check(OH_AVBuffer_GetBufferAttr(buffer.data, &attr),
          "Read video output timestamps");
    outputEnded_ = (attr.flags & AVCODEC_BUFFER_FLAGS_EOS) != 0;

    if (attr.size <= 0 || (attr.flags & AVCODEC_BUFFER_FLAGS_CODEC_DATA)) {
      return std::nullopt;
    }

    frame.seconds = attr.pts / timeUnits;

    if (!range.has(frame.seconds)) {
      return VideoRead::Discarded;
    }

    auto layout = buffer.layout;

    if (layout.format == VideoFormat::Unknown || layout.stride <= 0 ||
        layout.rows <= 0) {
      const Format format(OH_VideoDecoder_GetOutputDescription(decoder_.get()),
                          OH_AVFormat_Destroy);
      if (format) {
        layout = outputLayout(format.get());
      }
    }

    if (layout.format == VideoFormat::Unknown) {
      throw std::runtime_error("Unsupported HarmonyOS BGA output pixel format");
    }

    const auto *data = OH_AVBuffer_GetAddr(buffer.data);
    const auto capacity = OH_AVBuffer_GetCapacity(buffer.data);

    if (!data || attr.offset < 0 || attr.offset > capacity) {
      throw std::runtime_error("Invalid HarmonyOS BGA output buffer");
    }

    copyVideoPlanes(
        frame,
        {data + attr.offset, static_cast<std::size_t>(capacity - attr.offset)},
        layout.format, layout.width, layout.height, layout.left, layout.top,
        layout.stride, layout.rows);
    return VideoRead::Frame;
  }

  static constexpr double timeUnits = 1'000'000;
  OpenFile file_;
  std::unique_ptr<OH_AVSource, decltype(&OH_AVSource_Destroy)> source_{
      nullptr, OH_AVSource_Destroy};
  std::unique_ptr<OH_AVDemuxer, decltype(&OH_AVDemuxer_Destroy)> demuxer_{
      nullptr, OH_AVDemuxer_Destroy};
  std::shared_ptr<SurfaceState> surface_;
  std::mutex mutex_;
  std::condition_variable ready_;
  std::deque<Buffer> input_, output_;
  double duration_ = 0;
  int width_ = 0, height_ = 0;
  Layout layout_{};
  uint32_t videoTrack_ = 0;
  bool failed_ = false, inputEnded_ = false, outputEnded_ = false;
  std::unique_ptr<OH_AVCodec, decltype(&OH_VideoDecoder_Destroy)> decoder_{
      nullptr, OH_VideoDecoder_Destroy};
};
} // namespace

std::unique_ptr<VideoDecoder>
openHardwareVideo(const std::filesystem::path &path, VideoFormat preferred) {
  return std::make_unique<HarmonyVideo>(path, preferred);
}
} // namespace dnx::platform
