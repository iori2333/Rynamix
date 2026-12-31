#include <algorithm>
#include <optional>
#include <unordered_map>
#include <utility>

#include <dnx/game/chart_rules.h>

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

double chartBars(double seconds, const Chart &chart) {
  return seconds * chart.barPerMin / 60.0 + chart.timeOffset;
}
double audioSeconds(double bars, const Chart &chart) {
  return (bars - chart.timeOffset) * 60.0 / chart.barPerMin;
}

std::span<const Note>::iterator findNoteById(std::span<const Note> notes,
                                             NoteId id) {
  // Most native charts use the note ID as the array index. Imported or
  // reordered charts retain the original ID search as a fallback.
  const int index = std::to_underlying(id);
  if (index >= 0 && static_cast<std::size_t>(index) < notes.size() &&
      notes[index].id == id) {
    return notes.begin() + index;
  }
  return std::ranges::find(notes, id, &Note::id);
}

ChordHighlights chordHighlights(const Chart &chart) {
  struct Chord {
    std::array<std::optional<std::size_t>, 2> sides;
    std::array<std::optional<std::size_t>, 2> bottom;
  };
  const auto eligible = [](const Note &note) {
    return note.type == NoteType::Tap || note.type == NoteType::Hold;
  };
  const auto upperBound = [](const Note &note) {
    return note.position + note.width;
  };
  const std::array<const std::vector<Note> *, 2> sides{
      chart.laneEverActive(NoteSide::Left) ? &chart.notesLeft : nullptr,
      chart.laneEverActive(NoteSide::Right) ? &chart.notesRight : nullptr};
  std::unordered_map<float, Chord> chords;

  for (std::size_t side = 0; side < sides.size(); ++side) {
    if (const auto *notes = sides[side]) {
      const NoteSide noteSide = side == 0 ? NoteSide::Left : NoteSide::Right;
      for (std::size_t i = 0; i < notes->size(); ++i) {
        const auto &note = (*notes)[i];
        if (eligible(note) &&
            chart.regionAt(noteSide, note.time) != RegionType::None) {
          auto &topmost = chords[note.time].sides[side];
          if (!topmost || upperBound(note) > upperBound((*notes)[*topmost])) {
            topmost = i;
          }
        }
      }
    }
  }

  if (chords.empty()) {
    return {};
  }

  for (std::size_t i = 0; i < chart.notes.size(); ++i) {
    const auto &note = chart.notes[i];
    if (!eligible(note)) {
      continue;
    }
    const auto found = chords.find(note.time);
    if (found == chords.end()) {
      continue;
    }
    auto &[present, nearest] = found->second;
    if (present[0] &&
        (!nearest[0] || note.position < chart.notes[*nearest[0]].position)) {
      nearest[0] = i;
    }
    if (present[1] &&
        (!nearest[1] ||
         upperBound(note) > upperBound(chart.notes[*nearest[1]]))) {
      nearest[1] = i;
    }
  }

  ChordHighlights result;
  auto &bottom = result[static_cast<std::size_t>(NoteSide::Center)];
  bottom.resize(chart.notes.size());

  for (std::size_t side = 0; side < sides.size(); ++side) {
    if (sides[side]) {
      result[side + 1].resize(sides[side]->size());
    }
  }

  for (const auto &entry : chords) {
    const auto &chord = entry.second;
    for (std::size_t side = 0; side < sides.size(); ++side) {
      if (chord.sides[side] && (chord.bottom[side] || chord.sides[1 - side])) {
        result[side + 1][*chord.sides[side]] = true;
      }
      if (chord.bottom[side]) {
        bottom[*chord.bottom[side]] = true;
      }
    }
  }

  return result;
}

} // namespace dnx
