#pragma once
#include "dnx/game/playfield_visuals.h"
#include <vector>

namespace dnx {
class Renderer;
struct GameplayTheme;
game::FieldAnimations loadFieldAnimations();

// Own the textures behind a single theme's non-owning visual data.
class PlayfieldAssets {
public:
  void loadField(Renderer &renderer, const GameplayTheme &theme,
                 const game::FieldLayout &layout);
  void loadNotes(Renderer &renderer, const GameplayTheme &theme,
                 bool chordCue = false);
  void loadHits(Renderer &renderer, const GameplayTheme &theme);
  const game::PlayfieldVisuals &visuals() const { return visuals_; }

private:
  render::TextureView keep(render::Texture image);
  std::vector<render::Texture> textures_;
  game::PlayfieldVisuals visuals_;
};
} // namespace dnx
