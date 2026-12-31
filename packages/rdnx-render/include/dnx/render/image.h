#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include <dnx/render/geometry.h>

namespace dnx::render {
// Decoding and scaling may run on a worker. Upload on the device thread.
class Image {
public:
  Image();
  ~Image();
  Image(Image &&) noexcept;
  Image &operator=(Image &&) noexcept;
  static Image decode(std::span<const std::uint8_t> bytes);
  static Image png(std::span<const std::uint8_t> bytes, int maxSide);
  static Image svg(std::span<const std::uint8_t> bytes, Size size);
  static Image blank(Size size);
  explicit operator bool() const { return bool(surface_); }
  int width() const;
  int height() const;
  Image scaled(Size size) const;
  // Top and bottom non-opaque margin rows outside the opaque band.
  struct VerticalMargins {
    int top = 0, bottom = 0;
  };
  VerticalMargins translucentVerticalMargins() const;
  // Copy a horizontal slice, scaling its width to fit the destination.
  void blit(const Image &source, int x, int y, int width, int sourceX = 0,
            int sourceWidth = 0);
  // Composite two equal-sized RGBA canvases, retaining straight alpha.
  void overlay(const Image &foreground);

private:
  friend class Device;
  struct Surface;
  explicit Image(std::unique_ptr<Surface> surface);
  std::unique_ptr<Surface> surface_;
};
} // namespace dnx::render
