#include <dnx/tests/test.h>
#include "timing/frame_pacer.h"

int testMain() {
  using namespace dnx;
  render::detail::FramePacer pacer;
  constexpr auto second = 1'000'000'000ull;
  pacer.reset(FrameMode::Fps60, 0);
  expect(pacer.delay(100) == second / 60 - 100,
         "wait only for the remaining budget");
  pacer.finish(second / 60 + 100);
  expect(pacer.delay(second / 60 + 100) == second / 60 - 100,
         "small oversleep preserves cadence");
  pacer.finish(second);
  expect(pacer.delay(second) == second / 60,
         "missed frames reset the deadline");
  pacer.reset(FrameMode::Fps120, second);
  expect(pacer.delay(second) == second / 120 && pacer.fps() == 0,
         "mode change resets sampling");
  for (auto mode : {FrameMode::Unlimited, FrameMode::VSync}) {
    pacer.reset(mode, second);
    expect(!pacer.delay(second), "unlimited and vsync avoid extra waiting");
    for (int i = 1; i <= 30; ++i) {
      pacer.finish(second + i * second / 60);
    }
    near(pacer.fps(), 60, .001, "measure actual completed frames");
  }
  return 0;
}
