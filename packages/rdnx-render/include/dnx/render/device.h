#pragma once
#include "dnx/render/canvas.h"
#include <cstdint>
#include <string>
#include <vector>

namespace dnx::render {
class Image;
class Device {
public:
  static std::unique_ptr<Device> offscreen(Size output, Size logical);
  static std::vector<std::string> drivers();
  std::string driverName() const;
  ~Device();
  Device(const Device &) = delete;
  Device &operator=(const Device &) = delete;
  Canvas &canvas() { return canvas_; }
  void beginFrame(Color clear);
  void present();
  Size outputSize() const;
  Texture upload(Size size, std::span<const std::uint8_t> rgba);
  Texture upload(const Image &image);
  Texture createTarget(Size size);
  // Read back an output pixel. This synchronizes the device.
  Color readPixel(int x, int y) const;

  class Target {
  public:
    Target(const Target &) = delete;
    ~Target();
    Target(Device &device, const Texture &target);

  private:
    Device &device_;
    Texture target_;
  };
  void composite(const TextureView &target, float opacity);

private:
  friend struct detail::Backend;
  Device();
  std::unique_ptr<detail::Backend> backend_;
  Canvas canvas_;
};
} // namespace dnx::render
