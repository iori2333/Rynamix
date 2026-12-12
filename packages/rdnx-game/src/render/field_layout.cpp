#include "dnx/game/field_layout.h"

#include <algorithm>

namespace dnx::game {
float FieldRect::bottomInset(float y) const {
  return std::clamp(center.y + size.y / 2 - y, 0.f, size.y);
}
NoteMovement FieldLayout::movement(NoteSide side, ScrollTiming timing) const {
  if (side == NoteSide::Center)
    return {{pianoLine.center.x, pianoTravel.x},
            pianoLine.center,
            {pianoLine.center.x, pianoTravel.y},
            timing};
  const auto sidePoint = [&](float x) {
    return Point{side == NoteSide::Left ? canvas::mirrorX(x) : x,
                 sideLine.center.y};
  };
  return {sidePoint(canvas::centerX), sidePoint(sideLine.center.x),
          sidePoint(sideExit), timing};
}
} // namespace dnx::game
