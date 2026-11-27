#pragma once

#include "dnx/note_geometry.h"
#include "dnx/resources.h"

namespace dnx {
struct FieldRect {
  Point center;
  Point size;
};
struct HitFlashLayout {
  std::array<Point, 3> sizes;
  std::array<float, 3> pianoYOffsets;
  std::array<float, 3> padXOffsets;
  float padYOffset;
  Point mixerSize;
  Point mixerPivot;
};

class Layout {
public:
  void load(const ResourceId &file);
  float pianoWidth() const { return pianoWidth_; }
  float pianoLineCoreTop() const;
  float sideLineCoreInnerX() const;
  NoteMovement pianoMovement() const;
  NoteMovement sideMovement(bool hold) const;

  FieldRect pianoLine, sideLine, beatGlow, bottomShade, sideShade;
  float shadeOpacity;
  Point mixerSliderSize;
  Point digitSize;
  float digitSpacing;
  HitFlashLayout hitFlash;

private:
  float pianoWidth_ = 0;
  Point pianoTravel_;
  float sideExit_ = 0;
};
} // namespace dnx
