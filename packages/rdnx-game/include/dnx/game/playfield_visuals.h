#pragma once
#include "dnx/game/field_layout.h"
#include "dnx/render/animation.h"
#include "dnx/render/particles.h"
#include <array>

namespace dnx {
enum class ParticleDetail { Off = 0, More = 1, Less = 3 };

namespace game {
struct NoteStyle {
  float tailPivot = .3f;
  float patternLength = 180;
  float patternOpacity = .5f;
  float chordLength = 180;
};

struct NoteStrip {
  render::TextureView left, body, right;
};
struct NoteVisuals {
  NoteStrip tap, tapChord, chain, holdHead, holdTail, holdChordHead;
  std::array<render::TextureView, 2> holdRails, holdChordRails;
  render::TextureView chainEmblem, holdPattern, holdChordFill;
  NoteStyle style;
  render::AnimationClip piano, sideTap, sideChain, sideHold, exit, holding,
      holdMiss;
};

struct FieldAnimations {
  std::array<std::array<float, 3>, 3> colors{};
  std::array<float, 3> opacity{};
  float midpoint = 0;
  render::AnimationClip cue, beat;
};
struct FieldVisuals {
  render::TextureView pianoLine, sideLine, sliderBody, sliderFrame;
  FieldRect sideRect{};
  LineEdges edges{};
};

struct FlashSprite {
  render::TextureView image;
  Point size{};
  float pianoYOffset = 0, padXOffset = 0;
};
struct Flash {
  render::AnimationClip clip;
  Point pivot{};
  float referenceWidth = 1, padYOffset = 0;
  std::array<FlashSprite, 3> sprites;
};
struct HitParticles {
  render::TextureView texture;
  render::ParticleProfile profile;
};
struct HitVisuals {
  Flash flash, mixerFlash;
  std::array<HitParticles, 2> perfect, good, hold;
  HitParticles mixer;
};

struct PlayfieldVisuals {
  FieldVisuals field;
  NoteVisuals notes;
  HitVisuals hits;
};
} // namespace game
} // namespace dnx
