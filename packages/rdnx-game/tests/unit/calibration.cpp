#include <dnx/game/calibration.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx::game;

  OffsetCalibrator cal;
  expect(!cal.recommendedOffsetMs() && cal.sampleCount() == 0 && !cal.ready(),
         "new calibrator starts empty");

  // Beat phase calculation across bars and loop wrap.
  const auto b0 = cal.beatAt(0.10);
  expect(b0.beatIndex == 0, "beat 1 starts at 0.0 s");
  near(b0.beatProgress, 0.2, 1e-6, "beat 1 progress");
  const auto b3 = cal.beatAt(3.75);
  expect(b3.beatIndex == 3, "beat 4 spans 1.5..2.0 s of bar");
  near(b3.beatProgress, 0.5, 1e-6, "beat 4 progress");

  // Off-beat taps are rejected without adding samples.
  const auto offBeat = cal.recordTap(0.55, 0.55);
  expect(offBeat.outcome == TapOutcome::OffBeat && cal.sampleCount() == 0,
         "beat 2 tap is rejected as off-beat");

  // Wrap-around across loop boundary (7.98 s = -20 ms from beat 1 at 8.0/0.0
  // s).
  const auto early = cal.recordTap(7.98, 2.0);
  expect(early.outcome == TapOutcome::Accepted && early.deltaMs == -20 &&
             cal.sampleCount() == 1,
         "early tap before loop wrap produces negative delta");

  // Double-tap within minTapIntervalSeconds is ignored.
  const auto bounce = cal.recordTap(0.02, 2.2);
  expect(bounce.outcome == TapOutcome::TooSoon && cal.sampleCount() == 1,
         "immediate double-tap is ignored");

  // Trimmed mean resists extreme outliers across 8 samples.
  cal.reset();
  const double deltasSec[] = {0.038, 0.042,  0.280, 0.040,
                              0.039, -0.220, 0.041, 0.040};
  for (int i = 0; i < 8; ++i) {
    const double t = 2.0 * (i + 1) + deltasSec[i];
    const auto tap = cal.recordTap(t, 2.0 * (i + 1));
    expect(tap.outcome == TapOutcome::Accepted, "valid tap accepted");
  }
  expect(cal.complete() && cal.ready() && cal.sampleCount() == 8,
         "calibrator reaches target sample count");
  expect(cal.recommendedOffsetMs() == 40,
         "trimmed mean discards high and low outliers");

  const auto extra = cal.recordTap(18.04, 18.04);
  expect(extra.outcome == TapOutcome::Completed && cal.sampleCount() == 8,
         "taps after completion do not alter collected samples");

  // Clamping to [minOffsetMs, maxOffsetMs].
  cal.reset();
  const auto high = cal.recordTap(2.34, 2.34);
  expect(high.outcome == TapOutcome::Accepted &&
             cal.recommendedOffsetMs() == 300,
         "recommended offset clamps to maximum");
  return 0;
}
