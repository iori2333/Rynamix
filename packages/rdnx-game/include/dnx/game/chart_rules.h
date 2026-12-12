#pragma once
#include "dnx/game/judgment.h"

namespace dnx {
enum class NarrowMode { Off = 100, Percent75 = 75, Percent50 = 50 };
void applyNarrow(Chart &chart, NarrowMode mode);
struct ChartRules {
  bool mirror;
  NarrowMode narrow;
  JudgeMode judgeMode;
};

JudgeWindows prepareChart(Chart &chart, ChartRules rules);
} // namespace dnx
