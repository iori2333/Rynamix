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
    expect(pacer.p99Fps() == 0,
           "P99 tracking stays idle until explicitly enabled");
  }
  pacer.setTrackP99(true);
  pacer.reset(FrameMode::Unlimited, second);
  for (int i = 1; i <= 30; ++i) {
    pacer.finish(second + i * second / 60);
  }
  near(pacer.p99Fps(), 60, .001, "steady cadence keeps P99 equal to FPS");
  pacer.reset(FrameMode::Unlimited, 0);
  std::uint64_t now = 0;
  for (int i = 0; i < 118; ++i) {
    now += second / 120;
    pacer.finish(now);
  }
  for (int i = 0; i < 2; ++i) {
    now += second / 40;
    pacer.finish(now);
  }
  near(pacer.p99Fps(), 40, .05, "P99 FPS reflects the 99th-percentile frame");
  pacer.setTrackP99(false);
  expect(pacer.p99Fps() == 0, "disabling P99 tracking clears cached value");
  return 0;
}
