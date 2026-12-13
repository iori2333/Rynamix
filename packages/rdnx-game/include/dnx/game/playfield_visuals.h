#pragma once

#include <array>

#include <dnx/game/geometry.h>
#include <dnx/render/animation.h>
#include <dnx/render/image.h>
#include <dnx/render/particles.h>

namespace dnx::render {
class Device;
}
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
  render::TextureView chainEmblem, holdPattern, holdingPattern, holdChordFill;
  NoteStyle style;
};

struct JudgmentLine {
  render::Texture image;
  float edge;
  // Core followed by optional glow. Each has two caps and a stretchable body.
  static JudgmentLine compose(render::Device &,
                              const std::array<render::Image, 6> &,
                              float length, float center);
};

struct FieldVisuals {
  render::TextureView pianoLine, sideLine, sliderBody, sliderFrame;
  LineEdges edges{};
  render::Color apGlow, fcGlow, missGlow;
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
