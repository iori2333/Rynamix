#include <algorithm>
#include <cmath>

#include <dnx/game/geometry.h>
#include <dnx/game/judgment.h>

namespace dnx::game {
namespace {
float mixerSliderStep(float current, std::span<const Note> notes, double now,
                      double dt) {
  const auto first = std::ranges::lower_bound(notes, now, {}, &Note::time);
  const auto next = std::find_if(first, notes.end(), [](const Note &n) {
    return n.type == NoteType::Chain;
  });
  if (next == notes.end() || next->time - now >= .25) {
    return current;
  }
  const float target = mixerNoteCenter(*next);
  return std::lerp(current, target,
                   std::clamp(static_cast<float>(dt * 20), 0.f, 1.f));
}
} // namespace

void MixerState::advance(const Chart &chart, double now, double dt,
                         AutoPlayOptions autoplay) {
  if (autoplay.automatic(NoteSide::Left) &&
      chart.leftRegion == RegionType::Mixer) {
    positions[0] = clampMixerSliderY(
        mixerSliderStep(positions[0], chart.notesLeft, now, dt));
  }
  if (autoplay.automatic(NoteSide::Right) &&
      chart.rightRegion == RegionType::Mixer) {
    positions[1] = clampMixerSliderY(
        mixerSliderStep(positions[1], chart.notesRight, now, dt));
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
