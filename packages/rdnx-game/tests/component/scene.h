#pragma once
#include "dnx/game/playfield_visuals.h"
#include "dnx/render/device.h"
#include "dnx/tests/test.h"
#include <cmath>
#include <vector>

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
  dnx::game::FieldLayout layout{};
  std::vector<dnx::render::Texture> textures;
  Scene() {
    expect(device != nullptr, "offscreen playfield");
    layout.pianoWidth = 1500;
    layout.pianoLine = {{960, 940}, {1920, 41}};
    layout.sideLine = {{1810, 470}, {39, 940}};
    layout.pianoTravel = {-10, 1090};
    layout.sideExit = 1940;
    layout.sideShade = {{1920, 470}, {220, 940}};
    layout.shadeOpacity = .72f;
    layout.mixerSliderSize = {87, 242};
  }
  template <class Paint>
  dnx::render::TextureView texture(int width, int height, Paint paint) {
    std::vector<std::uint8_t> rgba;
    rgba.reserve(width * height * 4);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        const auto color = paint(x, y);
        for (int shift : {24, 16, 8, 0})
          rgba.push_back(static_cast<std::uint8_t>(color >> shift));
      }
    textures.push_back(device->upload({width, height}, rgba));
    return textures.back().view();
  }
  dnx::render::TextureView solid(int width, int height, std::uint32_t color) {
    return texture(width, height, [=](int, int) { return color; });
  }
  void clear() { device->canvas().clear({0, 0, 0, 1}); }
  int pixel(float x, float y) const {
    const auto p = device->canvas().viewport().toPixels({x, y});
    const auto c = device->readPixel(int(p.x), int(p.y));
    const auto channel = [](float v) { return int(std::lround(v * 255)); };
    return channel(c.r) << 16 | channel(c.g) << 8 | channel(c.b);
  }
};
} // namespace test
