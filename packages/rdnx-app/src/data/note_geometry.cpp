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
  const auto approach = [&](float t) {
    if (accel) {
      const float progress = std::clamp(t, 0.f, 1.f);
      // Accelerate along the approach and continue outside it at the
      // endpoint speed, so offscreen hold tails keep moving smoothly.
      t = progress * (.5f + .5f * progress) + (t - progress) * (.5f + progress);
    }
    return Point{std::lerp(start.x, end.x, t), std::lerp(start.y, end.y, t)};
  };
  // CNoteMovement.noteSetTime @ 0x146DE74: the branch is AFTER the note.
  if (now - 0.5 * perfectWindow > noteTime) {
    const auto from =
        approach(static_cast<float>(1.0 + 0.5 * perfectWindow * enterSpeed));
    const auto exitT =
        std::clamp(static_cast<float>((now - noteTime) * exitSpeed), 0.f, 1.f);
    return {std::lerp(from.x, exit.x, exitT),
            std::lerp(from.y, exit.y, exitT)};
  }
  return approach(static_cast<float>(1.0 - (noteTime - now) * enterSpeed));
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
bool pianoHitRegion(float x, float y) {
  // CMP_RegionPiano._hitRegion1 / _hitRegion2 from assets/layout.json.
  const bool region1 = x >= -750.f && x <= 750.f && y >= -940.f && y <= 260.f;
  const bool region2 = x >= -960.f && x <= 960.f && y >= -940.f && y <= -240.f;
  return region1 || region2;
}
bool sideHitRegion(RegionType region, NoteSide side, float x, float y) {
  if (y < -540.f || y > 540.f) {
    return false;
  }
  if (region == RegionType::Pad) {
    return side == NoteSide::Right ? x >= 610.f && x <= 2360.f
                                   : x >= -2360.f && x <= -610.f;
  }
  if (region == RegionType::Mixer) {
    return side == NoteSide::Right ? x >= 680.f && x <= 2360.f
                                   : x >= -2360.f && x <= -680.f;
  }
  return false;
}
float pianoTouchRectX(float worldX, float regionX, float pianoWidth) {
  // CMP_RegionPiano::checkHits @ 0x1465F80..0x1465FA0.
  return (worldX - regionX + pianoWidth * .5f) / pianoWidth * 5.f - .3f;
}
float sideTouchRectX(float worldY, float regionY) {
  // CMP_RegionPad::checkHits @ 0x1462B14..0x1462B38.
  return (worldY - regionY + 390.f) / 144.f - .3f;
}
float mixerTouchRectX(float sliderY) {
  // CMP_RegionMixer::checkHits @ 0x1460DEC..0x1460E20.
  return (sliderY + 390.f) / 144.f - .7638889f;
}
float clampMixerSliderY(float worldY) {
  // CMP_RegionMixer.m_sliderUpperBound / m_sliderLowerBound.
  return std::clamp(worldY, -305.f, 305.f);
}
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
