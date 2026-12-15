#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <SDL3/SDL_system.h>
#include <fcntl.h>
#include <jni.h>
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaExtractor.h>
#include <media/NdkMediaFormat.h>
#include <unistd.h>

#include <dnx/video_decoder.h>
#include "common/video_planes.h"

namespace dnx::platform {
namespace {
using Format = std::unique_ptr<AMediaFormat, decltype(&AMediaFormat_delete)>;

void check(media_status_t status, const char *operation) {
  if (status != AMEDIA_OK) {
    throw std::runtime_error(operation);
  }
}

std::string hardwareDecoder(const char *mime, int profile, bool allowP010) {
  auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());

  if (!env || !activity) {
    throw std::runtime_error("Android video services are unavailable");
  }

  const auto cls = env->GetObjectClass(activity);
  const auto method = env->GetStaticMethodID(
      cls, "bgaHardwareDecoder", "(Ljava/lang/String;II)Ljava/lang/String;");
  auto mediaType = env->NewStringUTF(mime);
  auto name = method && mediaType
                  ? static_cast<jstring>(env->CallStaticObjectMethod(
                        cls, method, mediaType, profile, allowP010 ? 1 : 0))
                  : nullptr;

  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    name = nullptr;
  }

  const char *text = name ? env->GetStringUTFChars(name, nullptr) : nullptr;
  const std::string result = text ? text : "";

  if (text) {
    env->ReleaseStringUTFChars(name, text);
  }

  if (name) {
    env->DeleteLocalRef(name);
  }

  if (mediaType) {
    env->DeleteLocalRef(mediaType);
  }

  env->DeleteLocalRef(cls);
  env->DeleteLocalRef(activity);

  if (result.empty()) {
    throw std::runtime_error(
        "No Android hardware decoder is available for the BGA");
  }

  return result;
}

int value(AMediaFormat *format, const char *key, int fallback = 0) {
  int32_t result = fallback;
  AMediaFormat_getInt32(format, key, &result);
  return result;
}

class AndroidVideo final : public VideoDecoder {
public:
  AndroidVideo(const std::filesystem::path &path, VideoFormat preferred) {
    extractor_.reset(AMediaExtractor_new());
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);

    if (!extractor_ || file < 0) {
      if (file >= 0) {
        close(file);
      }
      throw std::runtime_error("Could not open the Android BGA video");
    }

    const auto status = AMediaExtractor_setDataSourceFd(
        extractor_.get(), file, 0, lseek(file, 0, SEEK_END));
    close(file);
    check(status, "Open BGA video");

    for (std::size_t index = 0;

         index < AMediaExtractor_getTrackCount(extractor_.get()); ++index) {
      const Format track(
          AMediaExtractor_getTrackFormat(extractor_.get(), index),
          AMediaFormat_delete);
      const char *mime = nullptr;
      if (!track || !AMediaFormat_getString(track.get(), "mime", &mime) ||
          !std::string_view(mime).starts_with("video/")) {
        continue;
      }
      const auto selection = hardwareDecoder(
          mime, value(track.get(), "profile"), preferred != VideoFormat::NV12);
      const auto split = selection.find('\t');
      if (split == std::string::npos) {
        throw std::runtime_error("Invalid Android video decoder selection");
      }
      const auto name = selection.substr(0, split);
      const int requestedFormat = std::stoi(selection.substr(split + 1));
      int64_t duration = 0;
      AMediaFormat_getInt64(track.get(), "durationUs", &duration);
      duration_ = duration / timeUnits;
      check(AMediaExtractor_selectTrack(extractor_.get(), index),
            "Select the video track");
      codec_.reset(AMediaCodec_createCodecByName(name.c_str()));
      if (!codec_) {
        break;
      }
      AMediaFormat_setInt32(track.get(), "color-format", requestedFormat);
      readFormat(track.get());
      check(
          AMediaCodec_configure(codec_.get(), track.get(), nullptr, nullptr, 0),
          "Configure the Android hardware video decoder");
      check(AMediaCodec_start(codec_.get()),
            "Start the Android hardware video decoder");
      return;
    }
    throw std::runtime_error("No usable video track in the BGA");
  }

  double duration() const override { return duration_; }

  void seek(double seconds) override {
    check(AMediaExtractor_seekTo(extractor_.get(),
                                 static_cast<int64_t>(seconds * timeUnits),
                                 AMEDIAEXTRACTOR_SEEK_PREVIOUS_SYNC),
          "Seek BGA video");
    check(AMediaCodec_flush(codec_.get()), "Flush Android video buffers");
    inputEnded_ = outputEnded_ = false;
  }

  VideoRead read(VideoFrame &frame, VideoFrameRange range) override {
    for (int attempt = 0; attempt < 250 && !outputEnded_; ++attempt) {
      if (!inputEnded_) {
        feed();
      }
      AMediaCodecBufferInfo info{};
      const auto output =
          AMediaCodec_dequeueOutputBuffer(codec_.get(), &info, 4000);
      if (output == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
        const Format format(AMediaCodec_getOutputFormat(codec_.get()),
                            AMediaFormat_delete);
        if (format) {
          readFormat(format.get());
        }
      } else if (output >= 0) {
        outputEnded_ =
            (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) != 0;
        try {
          auto result = copy(frame, range, output, info);
          AMediaCodec_releaseOutputBuffer(codec_.get(), output, false);
          if (result) {
            return *result;
          }
        } catch (...) {
          AMediaCodec_releaseOutputBuffer(codec_.get(), output, false);
          throw;
        }
      }
    }

    if (!outputEnded_) {
      throw std::runtime_error("Android BGA decode timed out");
    }

    return VideoRead::End;
  }

private:
  void readFormat(AMediaFormat *format) {
    const int color = value(format, "color-format");
    if (color != p010 && color != nv12) {
      throw std::runtime_error("Unsupported Android BGA output pixel format");
    }
    pixelFormat_ = color == p010 ? VideoFormat::P010 : VideoFormat::NV12;
    codedWidth_ = value(format, "width", codedWidth_);
    codedHeight_ = value(format, "height", codedHeight_);
    left_ = value(format, "crop-left");
    top_ = value(format, "crop-top");
    width_ = value(format, "crop-right", codedWidth_ - 1) - left_ + 1;
    height_ = value(format, "crop-bottom", codedHeight_ - 1) - top_ + 1;
    const int bytesPerSample = color == p010 ? 2 : 1;
    const int minimumPitch = ((codedWidth_ + 1) / 2) * 2 * bytesPerSample;
    stride_ = value(format, "stride", minimumPitch);
    if (color == p010 && stride_ >= codedWidth_ && stride_ < minimumPitch) {
      stride_ *= bytesPerSample;
    }
    stride_ = std::max(minimumPitch, stride_);
    rows_ = std::max(codedHeight_, value(format, "slice-height"));
  }

  void feed() {
    const auto index = AMediaCodec_dequeueInputBuffer(codec_.get(), 0);
    if (index < 0) {
      return;
    }
    std::size_t capacity = 0;
    auto *buffer = AMediaCodec_getInputBuffer(codec_.get(), index, &capacity);
    if (!buffer) {
      throw std::runtime_error("Could not get an Android video input buffer");
    }
    const auto bytes =
        AMediaExtractor_readSampleData(extractor_.get(), buffer, capacity);
    inputEnded_ = bytes < 0;
    const auto timestamp =
        inputEnded_ ? 0 : AMediaExtractor_getSampleTime(extractor_.get());
    check(AMediaCodec_queueInputBuffer(
              codec_.get(), index, 0, inputEnded_ ? 0 : bytes, timestamp,
              inputEnded_ ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0),
          "Queue an Android video sample");
    if (!inputEnded_) {
      AMediaExtractor_advance(extractor_.get());
    }
  }

  std::optional<VideoRead> copy(VideoFrame &frame, VideoFrameRange range,
                                std::size_t index,
                                const AMediaCodecBufferInfo &info) {
    if (info.size <= 0 || (info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG)) {
      return std::nullopt;
    }
    frame.seconds = info.presentationTimeUs / timeUnits;
    if (!range.has(frame.seconds)) {
      return VideoRead::Discarded;
    }
    std::size_t capacity = 0;
    const auto *buffer =
        AMediaCodec_getOutputBuffer(codec_.get(), index, &capacity);
    if (!buffer || info.offset < 0 ||
        static_cast<std::size_t>(info.offset) > capacity)
      throw std::runtime_error("Invalid Android BGA output buffer");
    copyVideoPlanes(frame, {buffer + info.offset, capacity - info.offset},
                    pixelFormat_, width_, height_, left_, top_, stride_, rows_);
    return VideoRead::Frame;
  }

  static constexpr double timeUnits = 1'000'000;
  static constexpr int p010 = 54, nv12 = 21;
  std::unique_ptr<AMediaExtractor, decltype(&AMediaExtractor_delete)>
      extractor_{nullptr, AMediaExtractor_delete};
  std::unique_ptr<AMediaCodec, decltype(&AMediaCodec_delete)> codec_{
      nullptr, AMediaCodec_delete};
  double duration_ = 0;
  int codedWidth_ = 0, codedHeight_ = 0, width_ = 0, height_ = 0;
  int left_ = 0, top_ = 0, stride_ = 0, rows_ = 0;
  VideoFormat pixelFormat_ = VideoFormat::Unknown;
  bool inputEnded_ = false, outputEnded_ = false;
};
} // namespace

std::unique_ptr<VideoDecoder>
openHardwareVideo(const std::filesystem::path &path, VideoFormat preferred) {
  return std::make_unique<AndroidVideo>(path, preferred);
}
} // namespace dnx::platform
