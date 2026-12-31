#pragma once

#include <dnx/game/canvas.h>
#include <dnx/game/chart_rules.h>

namespace dnx {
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

float noteStart(const Note &note, NoteSide side);
float noteWidth(const Note &note, NoteSide side);
float mixerNoteCenter(const Note &note);
bool pianoHitRegion(float x, float y);
bool sideHitRegion(RegionType region, NoteSide side, float x, float y);
inline constexpr float touchWidth = .6f;
inline constexpr float mixerTouchWidth = 1.5277778f;
float pianoTouchRectX(float x);
float sideTouchRectX(float y);
std::optional<float> padTouchRectX(NoteSide side, Point point);
float mixerTouchRectX(float sliderY);
float clampMixerSliderY(float y);
bool touchRectOverlapsNote(const Note &note, float rectX, float rectWidth);

namespace game {
namespace field {
inline constexpr float pianoWidth = 1500;
inline constexpr float pianoY = 940;
inline constexpr float sideX = 1810;
inline constexpr float pianoOverscan = 10;
inline constexpr float sideOverscan = 20;
NoteMovement movement(NoteSide side, ScrollTiming timing);
} // namespace field

// The loaded theme's line cores determine the inner field edges.
struct LineEdges {
  float pianoTop = field::pianoY;
  float sideInnerX = field::sideX;
};
} // namespace game
} // namespace dnx
