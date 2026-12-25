#include <dnx/game/presentation.h>
#include <dnx/game/session.h>
#include <dnx/render/device.h>
#include <dnx/tests/test.h>

int testMain() {
  auto device = dnx::render::Device::offscreen({64, 64}, {64, 64});
  expect(device != nullptr, "offscreen device");
  auto &canvas = device->canvas();
  using namespace dnx;
  using namespace dnx::render;

  const auto makeClip = [&](float shade) {
    AnimationComposition clip;
    clip.duration = 1;
    auto &bg = clip.layers.emplace_back();
    bg.type = AnimationComposition::Layer::Type::Fill;
    bg.color = ColorTrack::constant({0, 0, 0, 1});
    bg.opacity = AnimationTrack::constant(shade);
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
