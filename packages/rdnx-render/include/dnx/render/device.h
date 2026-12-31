#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <dnx/render/canvas.h>
#include <dnx/render/frame_mode.h>
#include <dnx/render/video.h>

namespace dnx::render {
class Image;

class Device {
public:
  // The platform owns the window and must keep it alive until device teardown.
  static std::unique_ptr<Device> open(std::uint32_t windowId,
                                      const std::string &driver, Size logical);
  static std::unique_ptr<Device> offscreen(Size output, Size logical);
  static std::vector<std::string> drivers();
  std::string driverName() const;
  bool supportsVideoFormat(VideoFormat format) const;
  ~Device();
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;
  Canvas &canvas() { return canvas_; }
  void beginFrame(Color clear);
  void setFrameMode(FrameMode mode);
  void setVSyncWait(std::function<bool()> wait);
  void setFrameMetricsEnabled(bool enabled);
  FrameMode frameMode() const;
  double fps() const;
  double p99Fps() const;
  void present();
  Size outputSize() const;
  Texture upload(Size size, std::span<const std::uint8_t> rgba);
  Texture upload(const Image &image);
  Texture uploadOverlay(Image background, const Image &foreground);
  VideoFrame createVideoFrame();
  // Reuse the current texture when possible. A discarded frame keeps it intact.
  bool uploadVideo(Texture &current, const VideoFrame &frame);
  Texture createTarget(Size size);
  // Read back an output pixel. This synchronizes the device.
  Color readPixel(int x, int y) const;
  // Read a region in output pixels as tightly packed RGBA8 rows.
  std::vector<std::uint8_t> readPixels(int x, int y, Size size) const;

  class Target {
  public:
    Target(const Target &) = delete;
    ~Target();
    Target(Device &device, const Texture &target);
    Target(Device &device, const Texture &target, Size logical);

  private:
    Device &device_;
    Texture target_;
    Size previous_;
  };

  void composite(const TextureView &target, float opacity);
  // Opaque native backend handles for desktop tool overlays (e.g. Dear ImGui).
  void *nativeRenderer() const;
  void *nativeTexture(const TextureView &view) const;

private:
  friend struct detail::Backend;
  Device();
  std::unique_ptr<detail::Backend> backend_;
  Canvas canvas_;
};
} // namespace dnx::render
