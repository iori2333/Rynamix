#pragma once

#include <array>

#include <dnx/game/geometry.h>
#include <dnx/render/composition.h>
#include <dnx/render/image.h>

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
  float holdHeadFillInset = 0;
  float holdTailFillInset = 0;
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

struct HitVisuals {
  // [0] = piano (center), [1] = pad (side); inner index = Judgment (Perfect,
  // Good, Miss).
  std::array<std::array<render::AnimationComposition, 3>, 2> flash;
  render::AnimationComposition mixerFlash;
  std::array<render::AnimationComposition, 2> perfect, good, hold;
  render::AnimationComposition mixer;
};

struct PlayfieldVisuals {
  FieldVisuals field;
  NoteVisuals notes;
  HitVisuals hits;
};
} // namespace game
} // namespace dnx
