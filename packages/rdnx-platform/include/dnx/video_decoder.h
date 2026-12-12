#pragma once

#include <SDL3/SDL.h>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace dnx::platform {
// The decoder writes directly into storage provided by the caller.
struct VideoFrame {
  double seconds = 0;
  int pitch = 0;
  std::size_t uvOffset = 0;
  virtual Uint8 *mapPixels(int width, int height, int stride,
                           SDL_PixelFormat format) = 0;
  virtual void unmapPixels() = 0;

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
openHardwareVideo(const std::filesystem::path &path);
} // namespace dnx::platform
