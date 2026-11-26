#include "dnx/bga_video.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include "dnx/video_decoder.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <format>
#include <fstream>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace dnx {
namespace {
constexpr std::size_t bufferedFrames = 5;
constexpr double timestampTolerance = .00001;

std::string_view videoSuffix(std::string_view path) {
  const auto name = path.substr(path.rfind('/') + 1);
  const auto dot = name.rfind('.');
  return dot != std::string_view::npos && dot != 0 && dot + 1 < name.size()
             ? name.substr(dot)
             : std::string_view{};
}

class VideoFile {
public:
  ~VideoFile() { clear(); }
  void clear() {
    if (!path.empty()) {
      std::error_code error;
      std::filesystem::remove(path, error);
      path.clear();
    }
  }

  bool copy(const ResourceId &id, const std::atomic_bool &stopping) {
    static std::atomic_uint64_t serial = 0;
    auto input = resources().open(id);
    path = platform::settingsFile().parent_path() /
           std::format("video-{}-{}{}", SDL_GetTicksNS(),
                       serial.fetch_add(1, std::memory_order_relaxed),
                       videoSuffix(id.path()));
    std::ofstream output(path, std::ios::binary);
    std::array<char, 64 * 1024> buffer;
    while (!stopping.load()) {
      const auto count = SDL_ReadIO(input.get(), buffer.data(), buffer.size());
      output.write(buffer.data(), static_cast<std::streamsize>(count));
      if (!output) {
        throw std::runtime_error("Could not write the BGA cache file");
      }
      if (count == 0) {
        if (SDL_GetIOStatus(input.get()) != SDL_IO_STATUS_EOF) {
          throw std::runtime_error(SDL_GetError());
        }
        return true;
      }
    }
    return false;
  }

  std::filesystem::path path;
};

struct VideoLoop {
  double start, end;
};

std::optional<VideoLoop> readLoop(const std::filesystem::path &path,
                                  double duration) {
  // A final ISO BMFF uuid box with two big-endian timestamps in microseconds.
  constexpr std::array<Uint8, 24> header{
      0,    0,    0,    40,   'u',  'u',  'i',  'd',
      0x51, 0x4f, 0x53, 0x46, 0xad, 0xa9, 0x47, 0xd9,
      0xa5, 0x1b, 0x5e, 0x06, 0xfa, 0xfb, 0xb5, 0x67};
  std::array<Uint8, 40> box;
  std::ifstream file(path, std::ios::binary);
  file.seekg(-static_cast<std::streamoff>(box.size()), std::ios::end);
  if (!file.read(reinterpret_cast<char *>(box.data()), box.size()) ||
      !std::equal(header.begin(), header.end(), box.begin())) {
    return std::nullopt;
  }
  const auto seconds = [&](std::size_t offset) {
    Uint64 value;
    std::memcpy(&value, box.data() + offset, sizeof(value));
    return SDL_Swap64BE(value) / 1'000'000.0;
  };
  const VideoLoop loop{seconds(24), seconds(32)};
  if (loop.start + timestampTolerance < loop.end &&
      (duration <= 0 || loop.end <= duration + .002)) {
    return loop;
  }
  return std::nullopt;
}

class VideoStream {
public:
  explicit VideoStream(const std::filesystem::path &path)
      : decoder_(platform::openHardwareVideo(path)) {
    if (!decoder_) {
      throw std::runtime_error("Could not open the video decoder");
    }
    loop_ = readLoop(path, decoder_->duration());
  }

  void seek(double seconds) {
    offset_ = 0;
    first_ = 0;
    if (loop_ && seconds >= loop_->end) {
      const double length = loop_->end - loop_->start;
      const double phase = std::fmod(seconds - loop_->end, length);
      first_ = loop_->start;
      offset_ = seconds - (first_ + phase);
    }
    double target = seconds - offset_;
    if (const double duration = decoder_->duration(); duration > 0) {
      target = std::min(target, std::max(0.0, duration - timestampTolerance));
    }
    decoder_->seek(target);
  }

  bool read(platform::VideoFrame &frame, double target, bool canDrop,
            const std::atomic_bool &stopping) {
    bool rewound = false;
    while (!stopping.load()) {
      platform::VideoFrameRange range;
      range.first = first_ - timestampTolerance;
      if (loop_)
        range.end = loop_->end - timestampTolerance;
      const double end = loop_ ? loop_->end : decoder_->duration();
      if (canDrop && end > 0) {
        // Keep the final frames even if playback jumps beyond the clip.
        range.first = std::max(range.first, std::min(target - offset_, end) - .12);
      }
      const auto result = decoder_->read(frame, range);
      if (result == platform::VideoRead::Frame) {
        frame.seconds = std::max(first_, frame.seconds) + offset_;
        return true;
      }
      const bool eos = result == platform::VideoRead::End;
      if (loop_ && (eos || frame.seconds >= range.end)) {
        if (rewound)
          break;
        rewound = true;
        first_ = loop_->start;
        offset_ += loop_->end - first_;
        // Platform seeks can round to milliseconds. Land on the loop keyframe.
        decoder_->seek(std::min(first_ + .001, (first_ + loop_->end) / 2));
      } else if (eos) {
        break;
      }
    }
    return false;
  }

private:
  std::unique_ptr<platform::VideoDecoder> decoder_;
  std::optional<VideoLoop> loop_;
  double offset_ = 0, first_ = 0;
};

Texture createFrameTexture(Renderer &renderer,
                           const platform::VideoFrame &frame) {
  const auto props = SDL_CreateProperties();
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER,
                        frame.width);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER,
                        frame.height);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER,
                        frame.format);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
                        SDL_TEXTUREACCESS_STATIC);
  SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER,
                        SDL_COLORSPACE_BT709_LIMITED);
  Texture texture;
  texture.tex = SDL_CreateTextureWithProperties(renderer.handle(), props);
  SDL_DestroyProperties(props);
  texture.w = frame.width;
  texture.h = frame.height;
  if (texture.valid()) {
    SDL_SetTextureBlendMode(texture.tex, SDL_BLENDMODE_BLEND);
  }
  return texture;
}

RdnxVulkanUploadResult uploadFrame(Renderer &renderer, const Texture &texture,
                                  const platform::VideoFrame &frame) {
  if (frame.hasVulkanUpload())
    return frame.uploadVulkan(texture.tex);
  auto *transfer = frame.uploadBuffer();
  if (!transfer) {
    const bool updated =
        SDL_UpdateNVTexture(texture.tex, nullptr, frame.pixels.data(),
                            frame.pitch, frame.pixels.data() + frame.uvOffset,
                            frame.pitch);
    return updated ? RDNX_VULKAN_UPLOAD_OK : RDNX_VULKAN_UPLOAD_ERROR;
  }
  const auto rendererProps = SDL_GetRendererProperties(renderer.handle());
  auto *const *frameCommands = static_cast<SDL_GPUCommandBuffer *const *>(
      SDL_GetPointerProperty(rendererProps, "rdnx.renderer.gpu.frame_commands",
                             nullptr));
  const auto props = SDL_GetTextureProperties(texture.tex);
  auto *y = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(
      props, SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr));
  auto *uv = static_cast<SDL_GPUTexture *>(SDL_GetPointerProperty(
      props, SDL_PROP_TEXTURE_GPU_TEXTURE_UV_POINTER, nullptr));
  if (!frameCommands || !*frameCommands || !y || !uv)
    return RDNX_VULKAN_UPLOAD_ERROR;
  // This runs before the frame queues any draw using the video texture.
  auto *pass = SDL_BeginGPUCopyPass(*frameCommands);
  if (!pass)
    return RDNX_VULKAN_UPLOAD_ERROR;
  const auto uploadPlane = [&](SDL_GPUTexture *plane, Uint32 offset, Uint32 width,
                               Uint32 height, Uint32 bytesPerPixel) {
    const SDL_GPUTextureTransferInfo source{
        transfer, offset, static_cast<Uint32>(frame.pitch) / bytesPerPixel, height};
    SDL_GPUTextureRegion destination{};
    destination.texture = plane;
    destination.w = width;
    destination.h = height;
    destination.d = 1;
    // Both planes are fully replaced, so prior reads can keep their backing
    // image while this frame writes to a different one.
    SDL_UploadToGPUTexture(pass, &source, &destination, true);
  };
  const Uint32 bytes = frame.format == SDL_PIXELFORMAT_P010 ? 2 : 1;
  uploadPlane(y, 0, frame.width, frame.height, bytes);
  uploadPlane(uv, static_cast<Uint32>(frame.uvOffset), (frame.width + 1) / 2,
              (frame.height + 1) / 2, 2 * bytes);
  SDL_EndGPUCopyPass(pass);
  return RDNX_VULKAN_UPLOAD_OK;
}
} // namespace

struct BgaVideo::Worker {
  struct Request {
    ResourceId path;
    double seconds = 0;
    std::uint64_t source = 0, seek = 0;
    platform::VideoUploadTarget upload;
  } request;
  std::mutex mutex;
  std::condition_variable changed;
  std::deque<platform::VideoFrame> ready;
  std::array<platform::VideoFrame, bufferedFrames + 1> spare;
  std::size_t spareCount = 0;
  bool failed = false;
  std::atomic_bool stopping{false};
  std::thread thread{[this] { run(); }};

  ~Worker() {
    {
      std::lock_guard lock(mutex);
      stopping = true;
    }
    changed.notify_one();
    thread.join();
  }

  void recycle(platform::VideoFrame frame) {
    frame.releaseVulkanUpload();
    if (spareCount < spare.size())
      spare[spareCount++] = std::move(frame);
  }

  void recycleReady() {
    while (!ready.empty()) {
      recycle(std::move(ready.front()));
      ready.pop_front();
    }
  }

  void clearFrames() {
    ready.clear();
    while (spareCount)
      spare[--spareCount] = {};
  }

  void run() {
    VideoFile file;
    std::optional<VideoStream> stream;
    Request previous;
    bool exhausted = false, readable = false;
    while (!stopping.load()) {
      Request current;
      platform::VideoFrame frame;
      {
        std::unique_lock lock(mutex);
        changed.wait(lock, [&] {
          return stopping.load() || request.source != previous.source ||
                 request.seek != previous.seek ||
                 (stream && !exhausted && ready.size() < bufferedFrames);
        });
        if (stopping.load()) {
          break;
        }
        current = request;
        if (spareCount)
          frame = std::move(spare[--spareCount]);
      }
      const bool sourceChanged = previous.source != current.source;
      const bool seeked = previous.seek != current.seek;
      previous = current;
      try {
        if (sourceChanged) {
          stream.reset();
          file.clear();
          exhausted = readable = false;
          if (!current.path.empty() && file.copy(current.path, stopping)) {
            stream.emplace(file.path);
          }
        }
        if (!stream) {
          continue;
        }
        if (seeked || (sourceChanged && current.seconds > 0)) {
          stream->seek(current.seconds);
          exhausted = false;
        }
        // Decode ahead on the audio timeline, including across a loop boundary.
        frame.setUploadTarget(current.upload);
        const bool decoded =
            stream->read(frame, current.seconds, readable, stopping);
        if (!decoded && !readable && !stopping.load()) {
          throw std::runtime_error("BGA video contains no readable frames");
        }
        exhausted = !decoded;
        readable |= decoded;
        std::lock_guard lock(mutex);
        if (request.source == current.source && request.seek == current.seek) {
          // When catching up after a seek, keep only the latest overdue frame.
          if (!decoded) {
            recycle(std::move(frame));
          } else if (!ready.empty() && frame.seconds <= request.seconds &&
              ready.back().seconds <= request.seconds) {
            std::swap(ready.back(), frame);
            recycle(std::move(frame));
          } else {
            ready.push_back(std::move(frame));
          }
        }
      } catch (const std::exception &error) {
        dnx::println(stderr, "BGA {}: {}", current.path.path(), error.what());
        stream.reset();
        file.clear();
        std::lock_guard lock(mutex);
        if (request.source == current.source) {
          clearFrames();
          failed = true;
        }
      }
    }
  }
};

BgaVideo::BgaVideo() = default;
BgaVideo::~BgaVideo() = default;

Texture BgaVideo::takeFrame() { return std::exchange(texture_, Texture{}); }

void BgaVideo::clear() {
  worker_.reset();
  source_.clear();
  texture_ = {};
}

void BgaVideo::setSource(const ResourceId &path, SDL_Renderer *renderer) {
  if (source_ == path) {
    return;
  }
  source_ = path;
  texture_ = {};
  if (!worker_) {
    worker_ = std::make_unique<Worker>();
  }
  platform::VideoUploadTarget upload;
  if (renderer && !path.empty()) {
    upload.gpu = SDL_GetGPURendererDevice(renderer);
    upload.renderer = renderer;
    const auto props = SDL_GetRendererProperties(renderer);
    upload.vulkan = static_cast<const RdnxVulkanVideoUpload *>(
        SDL_GetPointerProperty(props, RDNX_PROP_VULKAN_VIDEO_UPLOAD, nullptr));
    if (upload.vulkan) {
      const auto *formats = static_cast<const SDL_PixelFormat *>(
          SDL_GetPointerProperty(props, SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER,
                                 nullptr));
      for (; formats && *formats != SDL_PIXELFORMAT_UNKNOWN; ++formats) {
        upload.nv12 |= *formats == SDL_PIXELFORMAT_NV12;
        upload.p010 |= *formats == SDL_PIXELFORMAT_P010;
      }
    }
  }
  {
    std::lock_guard lock(worker_->mutex);
    worker_->request.path = source_;
    worker_->request.seconds = 0;
    worker_->request.upload = upload;
    ++worker_->request.source;
    worker_->clearFrames();
    worker_->failed = false;
  }
  worker_->changed.notify_one();
}

void BgaVideo::freeze() {
  if (source_.empty()) {
    return;
  }
  {
    std::lock_guard lock(worker_->mutex);
    if (worker_->request.path.empty()) {
      return;
    }
    // Keep the displayed texture for the ending and the transition. The worker
    // can release the decoder and queued frames while the texture stays visible.
    worker_->request.path.clear();
    ++worker_->request.source;
    worker_->clearFrames();
  }
  worker_->changed.notify_one();
}

bool BgaVideo::awaitingFirstFrame() const {
  if (source_.empty() || texture_.valid()) {
    return false;
  }
  std::lock_guard lock(worker_->mutex);
  return !worker_->failed && !worker_->request.path.empty();
}

const Texture &BgaVideo::frame(Renderer &renderer,
                               std::optional<double> seconds) {
  if (source_.empty() || (!seconds && texture_.valid())) {
    return texture_;
  }
  std::optional<platform::VideoFrame> frame;
  bool refill = false;
  {
    std::lock_guard lock(worker_->mutex);
    if (seconds && worker_->request.path.empty()) {
      worker_->request.path = source_;
      worker_->request.seconds = std::max(0.0, *seconds);
      ++worker_->request.source;
      worker_->failed = false;
      refill = true;
    }
    if (worker_->failed) {
      texture_ = {};
      return texture_;
    }
    const double target =
        seconds ? std::max(0.0, *seconds) : worker_->request.seconds;
    if (target + .001 < worker_->request.seconds ||
        target > worker_->request.seconds + .5) {
      ++worker_->request.seek;
      worker_->recycleReady();
      refill = true;
    }
    worker_->request.seconds = target;
    while (!worker_->ready.empty() &&
           (worker_->ready.front().seconds <= target + .001 ||
            (!texture_.valid() && !frame))) {
      if (frame)
        worker_->recycle(std::move(*frame));
      frame = std::move(worker_->ready.front());
      worker_->ready.pop_front();
      refill = true;
    }
  }
  if (refill) {
    worker_->changed.notify_one();
  }
  if (frame) {
    const bool replace = !texture_.valid() || frame->width != texture_.w ||
                         frame->height != texture_.h || frame->format != format_;
    Texture next;
    if (replace) {
      next = createFrameTexture(renderer, *frame);
    }
    const Texture &target = replace ? next : texture_;
    const auto result = target.valid() ? uploadFrame(renderer, target, *frame)
                                       : RDNX_VULKAN_UPLOAD_ERROR;
    std::lock_guard lock(worker_->mutex);
    if (result == RDNX_VULKAN_UPLOAD_OK && replace) {
      texture_ = std::move(next);
      format_ = frame->format;
    } else if (result == RDNX_VULKAN_UPLOAD_ERROR) {
      texture_ = {};
      worker_->failed = true;
    }
    worker_->recycle(std::move(*frame));
  }
  return texture_;
}
} // namespace dnx
