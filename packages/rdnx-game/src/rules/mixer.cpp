#include "dnx/game/mixer.h"
#include <algorithm>

namespace dnx::game {
void MixerState::advance(const Chart &chart, double now, double dt,
                         AutoMode mode) {
  const bool both =
      mode == AutoMode::FullAuto || mode == AutoMode::LeftRightAuto;
  if ((both || mode == AutoMode::LeftAuto) &&
      chart.leftRegion == RegionType::Mixer) {
    positions[0] = clampMixerSliderY(
        mixerSliderStep(positions[0], chart.notesLeft, now, dt));
  }
  if ((both || mode == AutoMode::RightAuto) &&
      chart.rightRegion == RegionType::Mixer) {
    positions[1] = clampMixerSliderY(
        mixerSliderStep(positions[1], chart.notesRight, now, dt));
  }
}

void MixerState::seek(const Chart &chart, double bars, AutoMode mode) {
  *this = {};
  if (mode == AutoMode::Off)
    return;
  const double seconds = audioSeconds(bars, chart);
  constexpr double tick = 1.0 / 60;
  for (double elapsed = 0; elapsed < seconds; elapsed += tick) {
    advance(chart, chartBars(elapsed, chart), std::min(tick, seconds - elapsed),
            mode);
  }
}
} // namespace dnx::game
