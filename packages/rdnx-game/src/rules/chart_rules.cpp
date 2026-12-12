#include "dnx/game/chart_rules.h"
#include <utility>

namespace dnx {
void applyNarrow(Chart &chart, NarrowMode mode) {
  const float ratio = static_cast<int>(mode) / 100.f;
  for (auto *track : {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
    for (auto &note : *track) {
      note.position += note.width * (1 - ratio) * .5f;
      note.width *= ratio;
    }
  }
}

PreparedChart prepareChart(Chart chart, ChartRules rules) {
  if (rules.mirror) {
    for (auto &note : chart.notes) {
      note.position = 5.f - note.position - note.width;
    }
    std::swap(chart.notesLeft, chart.notesRight);
    std::swap(chart.leftRegion, chart.rightRegion);
  }
  applyNarrow(chart, rules.narrow);

  const auto windows = JudgeWindows::forDifficulty(chart.difficulty)
                           .scaledForTempo(chart.barPerMin, rules.judgeMode);
  return {std::move(chart), windows};
}
} // namespace dnx
