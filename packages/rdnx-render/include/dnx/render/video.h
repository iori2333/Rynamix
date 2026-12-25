#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace dnx::render {
struct VideoLoop {
  double start, end; // Seconds in the source, [start, end).
  bool operator==(const VideoLoop &) const = default;
};

enum class VideoFormat { NV12, P010, External };

struct VideoPlanes {
  std::uint8_t *pixels;
  std::size_t uvOffset;
};

struct ExternalVideoBuffer {
  void *handle = nullptr;
  int width = 0, height = 0;
  std::shared_ptr<void> owner;
};

// Create on the render thread. A decoder worker can map and fill a frame.
// Finish writing before submission and retire all frames before their device.
class VideoFrame {
public:
  VideoFrame();
  ~VideoFrame();
  VideoFrame(VideoFrame &&) noexcept;
  VideoFrame &operator=(VideoFrame &&) noexcept;
  VideoPlanes map(int width, int height, int pitch, VideoFormat format);
  void unmap();
  void attachExternal(ExternalVideoBuffer buffer);
  bool isExternal() const;
  void recycle();

private:
  friend class Device;
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace dnx::render
