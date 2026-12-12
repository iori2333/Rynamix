#pragma once
#include "dnx/game/note_geometry.h"

namespace dnx::game {
struct FieldRect {
  Point center{}, size{};
  float bottomInset(float y) const;
};
struct LineEdges {
  float pianoTop, sideInnerX;
};
struct FieldLayout {
  FieldRect pianoLine, sideLine, beatGlow, bottomShade, sideShade;
  float shadeOpacity = 0;
  Point mixerSliderSize{};
  float pianoWidth = 0;
  Point pianoTravel{};
  float sideExit = 0;
  NoteMovement movement(NoteSide side, ScrollTiming timing) const;
};
} // namespace dnx::game
