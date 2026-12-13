#include <array>

#include <dnx/render/device.h>
#include <dnx/render/layered_clip.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx::render;
  auto device = Device::offscreen({160, 160}, {160, 160});
  expect(device != nullptr, "offscreen device");
  auto &canvas = device->canvas();
  auto texture =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{255, 255, 255, 255});
  const auto constant = [](float value) {
    AnimationTrack::Curve curve;
    curve.constant = value;
    return AnimationTrack(std::move(curve));
  };
  LayeredClip clip;
  clip.timeline =
      AnimationClip(1, false,
                    {{"opacity", constant(1)},
                     {"shade", constant(0)},
                     {"frame", AnimationTrack(AnimationTrack::Curve{
                                   Interpolation::Linear, {{0, 0}, {1, 1}}})}});
  const std::array<Point, 6> points{
      {{0, 0}, {40, 0}, {0, 40}, {0, 0}, {160, 0}, {0, 160}}};
  clip.meshes.push_back({points, 2, {{0, 0}, {1, 0}, {0, 1}}, {0, 1, 2}});
  auto &layer = clip.layers.emplace_back();
  layer.texture = texture.view();
  layer.geometry = 0;
  layer.scaleX = layer.scaleY = layer.opacity = constant(1);

  LayeredRenderer renderer;
  const auto draw = [&](double time) {
    canvas.clear({0, 0, 0, 1});
    renderer.draw(canvas, clip, time);
    return device->readPixel(36, 36);
  };
  expect(draw(0).r == 0 && draw(.5).r > .9f && draw(1).r == 0,
         "mesh interpolation and completion");
  clip.timeline.setLoop(true);
  expect(draw(1.5).r > .9f, "repeat mesh");
  auto top = layer;
  top.geometry.reset();
  top.color = {0, 1, 0, 1};
  top.size = {100, 100};
  top.pivot = {0, 0};
  clip.layers.push_back(top);
  const auto pixel = draw(.5);
  expect(pixel.g > .9f && pixel.r < .01f, "sprite overlays mesh");
  return 0;
}
