#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>

namespace dnx::platform {
enum class VideoFormat { Unknown, NV12, P010, External };

// The decoder writes directly into storage provided by the caller.
struct VideoFrame {
  double seconds = 0;
  int pitch = 0;
  std::size_t uvOffset = 0;
  virtual std::uint8_t *mapPixels(int width, int height, int stride,
                                  VideoFormat format) = 0;
  virtual void unmapPixels() = 0;
  virtual bool attachExternalBuffer(void * /*handle*/, int /*width*/,
                                    int /*height*/,
                                    std::shared_ptr<void> /*owner*/) {
    return false;
  }

protected:
  ~VideoFrame() = default;
};

struct VideoFrameRange {
  double first = -std::numeric_limits<double>::infinity();
  double end = std::numeric_limits<double>::infinity();
  bool has(double seconds) const { return first <= seconds && seconds < end; }
};

enum class VideoRead { End, Discarded, Frame };

class VideoDecoder {
public:
  virtual ~VideoDecoder() = default;
  virtual double duration() const = 0;
  virtual void seek(double seconds) = 0;
  virtual VideoRead read(VideoFrame &frame, VideoFrameRange range) = 0;
};

std::unique_ptr<VideoDecoder>
openHardwareVideo(const std::filesystem::path &path,
                  VideoFormat preferred = VideoFormat::Unknown);
} // namespace dnx::platform
