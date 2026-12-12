#include "dnx/note_geometry.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <unordered_map>
#include <utility>

namespace dnx {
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
      chart.leftRegion == RegionType::None ? nullptr : &chart.notesLeft,
      chart.rightRegion == RegionType::None ? nullptr : &chart.notesRight};
  std::unordered_map<float, Chord> chords;
  for (std::size_t side = 0; side < sides.size(); ++side) {
    if (const auto *notes = sides[side]) {
      for (std::size_t i = 0; i < notes->size(); ++i) {
        const auto &note = (*notes)[i];
        if (eligible(note)) {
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
    if (present[0] && (!nearest[0] ||
                       note.position < chart.notes[*nearest[0]].position)) {
      nearest[0] = i;
    }
    if (present[1] && (!nearest[1] || upperBound(note) >
                                         upperBound(chart.notes[*nearest[1]]))) {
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
float ScrollTiming::departure(double barsSince) const {
  return std::clamp(static_cast<float>(barsSince * rate), 0.f, 1.f);
}
Point NoteMovement::at(double noteTime, double now,
                       double perfectWindow) const {
  const auto positionAt = [&](float t) {
    if (timing.accel) {
      const float progress = std::clamp(t, 0.f, 1.f);
      // Accelerate along the approach and continue outside it at the
      // endpoint speed, so offscreen hold tails keep moving smoothly.
      t = progress * (.5f + .5f * progress) + (t - progress) * (.5f + progress);
    }
    return Point{std::lerp(start.x, end.x, t), std::lerp(start.y, end.y, t)};
  };
  // CNoteMovement.noteSetTime @ 0x146DE74: the branch is AFTER the note.
  if (now - 0.5 * perfectWindow > noteTime) {
    const auto from = positionAt(timing.approach(-.5 * perfectWindow));
    const auto exitT = timing.departure(now - noteTime);
    return {std::lerp(from.x, exit.x, exitT),
            std::lerp(from.y, exit.y, exitT)};
  }
  return positionAt(timing.approach(noteTime - now));
}
ScrollTiming scrollTiming(float scrollSpeed, float barPerMin, bool accel) {
  // The original chart player travels 1.5 * scrollSpeed lengths per second.
  return {scrollSpeed / barPerMin * 90.f, accel};
}
float noteStart(const Note &note, NoteSide side, float pianoWidth) {
  // Side chart positions increase upwards from the lower edge of the lane.
  return side == NoteSide::Center ? (canvas::width - pianoWidth) / 2 +
                                        note.position * pianoWidth / 5.f
                                  : 900.f - note.position * 144.f;
}
float noteWidth(const Note &note, NoteSide side, float pianoWidth) {
  return note.width * (side == NoteSide::Center ? pianoWidth / 5.f : 144.f);
}
float mixerNoteCenter(const Note &note) {
  return 900.f - note.position * 144.f - note.width * 72.f;
}
bool pianoHitRegion(float x, float y) {
  return (x >= 210 && x <= 1710 && y >= 280 && y <= 1480) ||
         (x >= 0 && x <= canvas::width && y >= 780 && y <= 1480);
}
bool sideHitRegion(RegionType region, NoteSide side, float x, float y) {
  if (y < 0 || y > canvas::height)
    return false;
  const float rightX = side == NoteSide::Right ? x : canvas::mirrorX(x);
  return rightX <= 3320 && ((region == RegionType::Pad && rightX >= 1570) ||
                            (region == RegionType::Mixer && rightX >= 1640));
}
float pianoTouchRectX(float x, float pianoWidth) {
  return (x - (canvas::width - pianoWidth) / 2) / pianoWidth * 5.f - .3f;
}
float sideTouchRectX(float y) { return (930.f - y) / 144.f - .3f; }
float mixerTouchRectX(float sliderY) {
  return (930.f - sliderY) / 144.f - .7638889f;
}
float clampMixerSliderY(float y) { return std::clamp(y, 235.f, 845.f); }
bool touchRectOverlapsNote(const Note &note, float rectX, float rectWidth) {
  return note.position < rectX + rectWidth &&
         note.position + note.width > rectX;
}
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
double chartBars(double seconds, const Chart &chart) {
  return seconds * chart.barPerMin / 60.0 + chart.timeOffset;
}
double audioSeconds(double bars, const Chart &chart) {
  return (bars - chart.timeOffset) * 60.0 / chart.barPerMin;
}
} // namespace dnx
