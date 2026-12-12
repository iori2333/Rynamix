#pragma once

#include "dnx/note_geometry.h"
#include "dnx/resources.h"

namespace dnx {
struct FieldRect {
  Point center;
  Point size;
};
struct LineEdges {
  float pianoTop, sideInnerX;
};
class Layout {
public:
  void load(const ResourceId &file);
  float pianoWidth() const { return pianoWidth_; }
  NoteMovement pianoMovement() const;
  NoteMovement sideMovement(bool hold) const;

  FieldRect pianoLine, sideLine, beatGlow, bottomShade, sideShade;
  float shadeOpacity;
  Point mixerSliderSize;
  Point digitSize;
  float digitSpacing;

private:
  float pianoWidth_ = 0;
  Point pianoTravel_;
  float sideExit_ = 0;
};
} // namespace dnx
