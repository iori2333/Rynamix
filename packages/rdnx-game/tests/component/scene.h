#pragma once

#include <cmath>
#include <vector>

#include <dnx/game/playfield_visuals.h>
#include <dnx/render/device.h>
#include <dnx/tests/test.h>

namespace test {
inline dnx::render::AnimationTrack constant(float value) {
  dnx::render::AnimationTrack::Curve curve;
  curve.constant = value;
  return dnx::render::AnimationTrack(std::move(curve));
}

// Own the synthetic textures for as long as the playfield borrows their views.
struct Scene {
  std::unique_ptr<dnx::render::Device> device =
      dnx::render::Device::offscreen({1920, 1080}, {1920, 1080});
  std::vector<dnx::render::Texture> textures;
  Scene() { expect(device != nullptr, "offscreen playfield"); }

  template <class Paint>
  dnx::render::TextureView texture(int width, int height, Paint paint) {
    std::vector<std::uint8_t> rgba;
    rgba.reserve(width * height * 4);
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const auto color = paint(x, y);
        for (int shift : {24, 16, 8, 0}) {
          rgba.push_back(static_cast<std::uint8_t>(color >> shift));
        }
      }
    }
    textures.push_back(device->upload({width, height}, rgba));
    return textures.back().view();
  }

  dnx::render::TextureView solid(int width, int height, std::uint32_t color) {
    return texture(width, height, [=](int, int) { return color; });
  }

  void clear() { device->canvas().clear({0, 0, 0, 1}); }

  struct Snapshot {
    dnx::render::Viewport viewport;
    dnx::render::Size size;
    std::vector<std::uint8_t> rgba;

    int pixel(float x, float y) const {
      const auto p = viewport.toPixels({x, y});
      const int px = int(p.x), py = int(p.y);
      const std::size_t i =
          (static_cast<std::size_t>(py) * size.width + px) * 4;
      return (int(rgba[i]) << 16) | (int(rgba[i + 1]) << 8) | int(rgba[i + 2]);
    }
  };

  Snapshot capture() const {
    const auto size = device->outputSize();
    return {device->canvas().viewport(), size, device->readPixels(0, 0, size)};
  }

  int pixel(float x, float y) const {
    const auto p = device->canvas().viewport().toPixels({x, y});
    const auto c = device->readPixel(int(p.x), int(p.y));
    const auto channel = [](float v) { return int(std::lround(v * 255)); };
    return channel(c.r) << 16 | channel(c.g) << 8 | channel(c.b);
  }
};
} // namespace test
