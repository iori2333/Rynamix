#include "dnx/game/background.h"
#include "dnx/game/layered_clip.h"
#include "dnx/render/device.h"
#include "dnx/tests/test.h"
#include <array>
#include <cmath>
#include <memory>
#include <utility>

int testMain() {
  auto device = dnx::render::Device::offscreen({1920, 1080}, {1920, 1080});
  expect(device != nullptr, "offscreen device");
  auto &canvas = device->canvas();
  std::array<std::uint8_t, 64> pixels;
  for (unsigned i = 0; i < pixels.size(); i += 4) {
    pixels[i] = 230;
    pixels[i + 1] = 50;
    pixels[i + 2] = 100;
    pixels[i + 3] = 255;
  }
  auto texture = device->upload({4, 4}, pixels);
  dnx::game::drawBackground(canvas, texture.view(), 1);
  dnx::game::drawBackground(canvas, {}, 1);
  for (int x : {0, 960, 1919}) {
    const auto color = device->readPixel(x, 1079);
    expect(std::abs(color.r * 255 - 230) < 1 &&
               std::abs(color.g * 255 - 50) < 1 &&
               std::abs(color.b * 255 - 100) < 1,
           "Background covers the canvas");
  }

  // Render an in-memory two-frame mesh without a resource mount or UI context.
  using namespace dnx;
  const auto constant = [](float value) {
    AnimationTrack::Curve curve;
    curve.constant = value;
    return AnimationTrack(std::move(curve));
  };
  game::LayeredClip clip;
  clip.timeline =
      AnimationClip(1, false,
                    {{"opacity", constant(1)},
                     {"shade", constant(0)},
                     {"frame", AnimationTrack(AnimationTrack::Curve{
                                   Interpolation::Linear, {{0, 0}, {1, 1}}})}});
  const std::array<render::Point, 6> points{
      {{0, 0}, {40, 0}, {0, 40}, {0, 0}, {160, 0}, {0, 160}}};
  clip.meshes.push_back({points, 2, {{0, 0}, {1, 0}, {0, 1}}, {0, 1, 2}});
  auto &layer = clip.layers.emplace_back();
  layer.texture = texture.view();
  layer.geometry = 0;
  layer.scaleX = layer.scaleY = layer.opacity = constant(1);
  game::EndingRenderer ending;
  auto drawn = [&](EndingKind kind, double elapsed) {
    canvas.clear({0, 0, 0, 1});
    ending.draw(canvas, {clip, clip, clip}, {kind, elapsed});
    return device->readPixel(36, 36).r != 0;
  };
  expect(!drawn(EndingKind::FullCombo, 0) && drawn(EndingKind::FullCombo, .5) &&
             !drawn(EndingKind::FullCombo, 1) &&
             !drawn(EndingKind::Cleared, .5),
         "mesh interpolates between frames and disappears on completion");
  return 0;
}
