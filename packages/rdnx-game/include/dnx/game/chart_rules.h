#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <utility>

#include <dnx/game/model.h>

namespace dnx {
enum class NoteSide { Center, Left, Right };
inline constexpr std::array noteSides{NoteSide::Center, NoteSide::Left,
                                      NoteSide::Right};
inline std::span<const Note> notesFor(const Chart &chart, NoteSide side) {
  switch (side) {
  case NoteSide::Center:
    return chart.notes;
  case NoteSide::Left:
    return chart.notesLeft;
  case NoteSide::Right:
    return chart.notesRight;
  }
  std::unreachable();
}

std::span<const Note>::iterator findNoteById(std::span<const Note> notes,
                                             NoteId id);
double chartBars(double audioSeconds, const Chart &chart);
double audioSeconds(double bars, const Chart &chart);

using ChordHighlights = std::array<std::vector<std::uint8_t>, 3>;
ChordHighlights chordHighlights(const Chart &chart);

enum class AutoMode { Off, LeftAuto, RightAuto, LeftRightAuto, FullAuto };

struct AutoPlayOptions {
  AutoMode mode = AutoMode::Off;

  bool automatic(NoteSide side) const {
    return mode == AutoMode::FullAuto ||
           (side == NoteSide::Left &&
            (mode == AutoMode::LeftAuto || mode == AutoMode::LeftRightAuto)) ||
           (side == NoteSide::Right &&
            (mode == AutoMode::RightAuto || mode == AutoMode::LeftRightAuto));
  }
};

enum class NarrowMode { Off = 100, Percent75 = 75, Percent50 = 50 };
void applyNarrow(Chart &chart, NarrowMode mode);

struct ChartRules {
  bool mirror = false;
  NarrowMode narrow = NarrowMode::Off;
  JudgeMode judgeMode = JudgeMode::Default;
};

struct PreparedChart {
  Chart chart;
  JudgeWindows windows;
};

PreparedChart prepareChart(Chart chart, ChartRules rules);
} // namespace dnx
