#pragma once
#include "dnx/model.h"
#include <array>
#include <span>
#include <utility>

namespace dnx {
enum class NoteSide { Center, Left, Right };
inline constexpr std::array noteSides{NoteSide::Center, NoteSide::Left,
                                      NoteSide::Right};
using ChordHighlights = std::array<std::vector<std::uint8_t>, 3>;
ChordHighlights chordHighlights(const Chart &chart);
struct Point {
  float x, y;
};
struct NoteMovement {
  Point start, end, exit;
  float enterSpeed, exitSpeed;
  bool accel = false;
  Point at(double noteTime, double now, double perfectWindow) const;
};
std::span<const Note>::iterator findNoteById(std::span<const Note> notes,
                                             NoteId id);
float normalizedDropSpeed(float scrollSpeed, float barPerMin);
float noteStart(const Note &note, NoteSide side, float pianoWidth);
float noteWidth(const Note &note, NoteSide side, float pianoWidth);
Point projectNote(Point local, NoteSide side, bool hold);
float mixerNoteCenter(const Note &note);
bool pianoHitRegion(float x, float y);
bool sideHitRegion(RegionType region, NoteSide side, float x, float y);
float pianoTouchRectX(float worldX, float regionX, float pianoWidth);
float sideTouchRectX(float worldY, float regionY);
float mixerTouchRectX(float sliderY);
float clampMixerSliderY(float worldY);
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

bool touchRectOverlapsNote(const Note &note, float rectX, float rectWidth);
float mixerSliderStep(float current, std::span<const Note> notes, double now,
                      double dt);
double chartBars(double audioSeconds, const Chart &chart);
double audioSeconds(double bars, const Chart &chart);
} // namespace dnx
