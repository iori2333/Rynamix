#include <algorithm>
#include <cmath>

#include <dnx/game/geometry.h>
#include <dnx/game/judgment.h>

namespace dnx::game {
namespace {
float mixerSliderStep(float current, const Chart &chart, NoteSide side,
                      std::span<const Note> notes, double now, double dt) {
  const auto first = std::ranges::lower_bound(notes, now, {}, &Note::time);
  const auto next = std::find_if(first, notes.end(), [&](const Note &n) {
    return n.type == NoteType::Chain &&
           chart.regionAt(side, n.time) == RegionType::Mixer;
  });
  if (next == notes.end() || next->time - now >= .25) {
    return current;
  }
  const float target = mixerNoteCenter(*next);
  return std::lerp(current, target,
                   std::clamp(static_cast<float>(dt * 20), 0.f, 1.f));
}

bool mixerAutoActive(const Chart &chart, NoteSide side, double now) {
  if (chart.regionAt(side, now) == RegionType::Mixer) {
    return true;
  }
  if (const auto next = chart.nextSideSwitch(side, now)) {
    return next->toRegion == RegionType::Mixer &&
           (next->nextNoteTime - now) <= 0.25;
  }
  return false;
}
} // namespace

void MixerState::advance(const Chart &chart, double now, double dt,
                         AutoPlayOptions autoplay) {
  if (autoplay.automatic(NoteSide::Left) &&
      mixerAutoActive(chart, NoteSide::Left, now)) {
    positions[0] = clampMixerSliderY(mixerSliderStep(
        positions[0], chart, NoteSide::Left, chart.notesLeft, now, dt));
  }
  if (autoplay.automatic(NoteSide::Right) &&
      mixerAutoActive(chart, NoteSide::Right, now)) {
    positions[1] = clampMixerSliderY(mixerSliderStep(
        positions[1], chart, NoteSide::Right, chart.notesRight, now, dt));
  }
}

void MixerState::seek(const Chart &chart, double bars,
                      AutoPlayOptions autoplay) {
  *this = {};
  if (autoplay.mode == AutoMode::Off) {
    return;
  }
  const double seconds = audioSeconds(bars, chart);
  constexpr double tick = 1.0 / 60;
  for (double elapsed = 0; elapsed < seconds; elapsed += tick) {
    advance(chart, chartBars(elapsed, chart), std::min(tick, seconds - elapsed),
            autoplay);
  }
}
} // namespace dnx::game
