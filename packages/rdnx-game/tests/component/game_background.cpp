#include "dnx/game/background.h"
#include "dnx/game/ending_renderer.h"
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
  dnx::game::drawBackground(canvas, {{}, texture.view(), {}}, 1, 0);
  for (int x : {0, 960, 1919}) {
    const auto color = device->readPixel(x, 1079);
    expect(std::abs(color.r * 255 - 230) < 1 &&
               std::abs(color.g * 255 - 50) < 1 &&
               std::abs(color.b * 255 - 100) < 1,
           "Background covers the canvas");
  }

  pixels.fill(255);
  auto video = device->upload({4, 4}, pixels);
  dnx::game::drawBackground(canvas, {{}, texture.view(), video.view()}, 1,
                            .25f);
  near(device->readPixel(960, 540).g, .75, .01,
       "video takes priority and receives shade");
  dnx::game::drawBackground(canvas, {video.view(), texture.view(), {}}, .5f, 0);
  near(device->readPixel(960, 540).g, .5 + 25. / 255, .015,
       "transition keeps previous frame under the cover");
  canvas.clear({0, 0, 0, 1});
  dnx::game::drawBackground(canvas, {video.view(), {}, {}}, .75f, 0);
  near(device->readPixel(960, 540).g, .25, .01,
       "without a cover the old frame fades to the clear color");
  using namespace dnx;
  using namespace dnx::render;
  const auto constant = [](float value) {
    AnimationTrack::Curve curve;
    curve.constant = value;
    return AnimationTrack(std::move(curve));
  };

  const auto makeClip = [&](float shade) {
    LayeredClip clip;
    clip.timeline = AnimationClip(
        1, false, {{"opacity", constant(1)}, {"shade", constant(shade)}});
    return clip;
  };
  auto ap = makeClip(.25f), fc = makeClip(.5f), failed = makeClip(1);
  game::EndingRenderer ending;
  auto drawn = [&](EndingKind kind, double elapsed) {
    canvas.clear({1, 1, 1, 1});
    ending.draw(canvas, {ap, fc, failed}, {kind, elapsed});
    return device->readPixel(36, 36).r;
  };
  near(drawn(EndingKind::AllPerfect, .5), .75, .01, "AP clip");
  near(drawn(EndingKind::FullCombo, .5), .5, .01, "FC clip");
  near(drawn(EndingKind::Failed, .5), 0, .01, "failed clip");
  near(drawn(EndingKind::Cleared, .5), 1, .01, "no clear clip");
  near(drawn(EndingKind::FullCombo, 1), 1, .01, "finished clip");
  return 0;
}
