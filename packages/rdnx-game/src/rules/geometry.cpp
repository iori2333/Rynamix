#include <algorithm>
#include <cmath>

#include <dnx/game/geometry.h>

namespace dnx {
namespace {
using game::field::pianoWidth;
constexpr float pianoLeft = (canvas::width - pianoWidth) / 2;
} // namespace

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
    return {std::lerp(from.x, exit.x, exitT), std::lerp(from.y, exit.y, exitT)};
  }
  return positionAt(timing.approach(noteTime - now));
}
ScrollTiming scrollTiming(float scrollSpeed, float barPerMin, bool accel) {
  // The original chart player travels 1.5 * scrollSpeed lengths per second.
  return {scrollSpeed / barPerMin * 90.f, accel};
}

float noteStart(const Note &note, NoteSide side) {
  // Side chart positions increase upwards from the lower edge of the lane.
  return side == NoteSide::Center ? pianoLeft + note.position * pianoWidth / 5.f
                                  : 900.f - note.position * 144.f;
}

float noteWidth(const Note &note, NoteSide side) {
  return note.width * (side == NoteSide::Center ? pianoWidth / 5.f : 144.f);
}

float mixerNoteCenter(const Note &note) {
  return 900.f - note.position * 144.f - note.width * 72.f;
}

bool pianoHitRegion(float x, float y) {
  return (x >= pianoLeft && x <= canvas::mirrorX(pianoLeft) && y >= 280 &&
          y <= 1480) ||
         (x >= 0 && x <= canvas::width && y >= 780 && y <= 1480);
}

bool sideHitRegion(RegionType region, NoteSide side, float x, float y) {
  if (y < 0 || y > canvas::height) {
    return false;
  }
  const float rightX = side == NoteSide::Right ? x : canvas::mirrorX(x);
  return rightX <= 3320 && ((region == RegionType::Pad && rightX >= 1570) ||
                            (region == RegionType::Mixer && rightX >= 1640));
}

float pianoTouchRectX(float x) {
  return (x - pianoLeft) / pianoWidth * 5.f - touchWidth / 2;
}

float sideTouchRectX(float y) { return (930.f - y) / 144.f - touchWidth / 2; }

std::optional<float> padTouchRectX(NoteSide side, Point point) {
  if (side == NoteSide::Center) {
    return pianoHitRegion(point.x, point.y)
               ? std::optional{pianoTouchRectX(point.x)}
               : std::nullopt;
  }
  return sideHitRegion(RegionType::Pad, side, point.x, point.y)
             ? std::optional{sideTouchRectX(point.y)}
             : std::nullopt;
}

float mixerTouchRectX(float sliderY) {
  return (930.f - sliderY) / 144.f - mixerTouchWidth / 2;
}

float clampMixerSliderY(float y) { return std::clamp(y, 235.f, 845.f); }

bool touchRectOverlapsNote(const Note &note, float rectX, float rectWidth) {
  return note.position < rectX + rectWidth &&
         note.position + note.width > rectX;
}

namespace game::field {
NoteMovement movement(NoteSide side, ScrollTiming timing) {
  if (side == NoteSide::Center) {
    return {{canvas::centerX, -pianoOverscan},
            {canvas::centerX, pianoY},
            {canvas::centerX, canvas::height + pianoOverscan},
            timing};
  }
  const auto sidePoint = [side](float x) {
    return Point{side == NoteSide::Left ? canvas::mirrorX(x) : x, pianoY / 2};
  };
  return {sidePoint(canvas::centerX), sidePoint(sideX),
          sidePoint(canvas::width + sideOverscan), timing};
}
} // namespace game::field
} // namespace dnx
