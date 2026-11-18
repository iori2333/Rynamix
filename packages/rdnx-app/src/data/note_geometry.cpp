#include "dnx/note_geometry.h"
#include <algorithm>
#include <cmath>

namespace dnx {
std::span<const Note>::iterator findNoteById(std::span<const Note> notes,
                                             int id) {
  // Most native charts use the note ID as the array index. Imported or
  // reordered charts retain the original ID search as a fallback.
  if (id >= 0 && static_cast<std::size_t>(id) < notes.size() &&
      notes[id].id == id) {
    return notes.begin() + id;
  }
  return std::ranges::find(notes, id, &Note::id);
}
Point NoteMovement::at(double noteTime, double now,
                       double perfectWindow) const {
  // CNoteMovement.noteSetTime @ 0x146DE74: the branch is AFTER the note.
  if (now - 0.5 * perfectWindow > noteTime) {
    const auto t = static_cast<float>(1.0 + 0.5 * perfectWindow * enterSpeed);
    const auto exitT =
        std::clamp(static_cast<float>((now - noteTime) * exitSpeed), 0.f, 1.f);
    return {std::lerp(std::lerp(start.x, end.x, t), exit.x, exitT),
            std::lerp(std::lerp(start.y, end.y, t), exit.y, exitT)};
  }
  const auto t = static_cast<float>(1.0 - (noteTime - now) * enterSpeed);
  return {std::lerp(start.x, end.x, t), std::lerp(start.y, end.y, t)};
}
float normalizedDropSpeed(float scrollSpeed, float barPerMin) {
  // CMapPlayer.<load>.MoveNext @ 0x145A9E8..0x145AA38.
  // Region.setNoteList then uses 2*DROP_SPEED per bar, giving 1.5*speed per
  // second.
  return scrollSpeed / barPerMin * 45.f;
}
float noteStart(const Note &note, NoteSide side, float pianoWidth) {
  return side == NoteSide::Center
             ? note.position * pianoWidth / 5.f - pianoWidth / 2.f
             : note.position * 144.f - 360.f;
}
float noteWidth(const Note &note, NoteSide side, float pianoWidth) {
  return note.width * (side == NoteSide::Center ? pianoWidth / 5.f : 144.f);
}
Point projectNote(Point local, NoteSide side, bool hold) {
  if (side == NoteSide::Center) {
    return local;
  }
  if (hold) {
    local = {-local.y, local.x}; // PadHoldNote root rotates 90 degrees.
  }
  if (side == NoteSide::Left) {
    local.x = -local.x;
  }
  return local;
}
float mixerNoteCenter(const Note &note) {
  return note.position * 144.f - 360.f + note.width * 72.f;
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
