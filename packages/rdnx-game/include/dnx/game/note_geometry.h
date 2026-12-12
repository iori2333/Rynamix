#pragma once
#include "dnx/game/canvas.h"
#include "dnx/game/model.h"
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
struct ScrollTiming {
  float rate; // Travel lengths per chart bar.
  bool accel = false;
  double travelBars() const { return 1.0 / rate; }
  // Keep approach progress unbounded so long Hold tails can extend offscreen.
  float approach(double barsUntil) const {
    return static_cast<float>(1.0 - barsUntil * rate);
  }
  float departure(double barsSince) const;
};
ScrollTiming scrollTiming(float scrollSpeed, float barPerMin,
                          bool accel = false);
struct NoteMovement {
  Point start, end, exit;
  ScrollTiming timing;
  Point at(double noteTime, double now, double perfectWindow) const;
};
std::span<const Note>::iterator findNoteById(std::span<const Note> notes,
                                             NoteId id);
float noteStart(const Note &note, NoteSide side, float pianoWidth);
float noteWidth(const Note &note, NoteSide side, float pianoWidth);
float mixerNoteCenter(const Note &note);
bool pianoHitRegion(float x, float y);
bool sideHitRegion(RegionType region, NoteSide side, float x, float y);
float pianoTouchRectX(float x, float pianoWidth);
float sideTouchRectX(float y);
float mixerTouchRectX(float sliderY);
float clampMixerSliderY(float y);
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
