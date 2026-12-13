#pragma once

#include <vector>

#include <dnx/game/playfield_visuals.h>

namespace dnx {
class ThemeLoader;

// Own the textures behind a single theme's non-owning visual data.
class PlayfieldAssets {
public:
  void loadField(ThemeLoader &loader);
  void loadNotes(ThemeLoader &loader, bool chordCue = false);
  void loadHits(ThemeLoader &loader);
  const game::PlayfieldVisuals &visuals() const { return visuals_; }

private:
  render::TextureView keep(render::Texture image);
  std::vector<render::Texture> textures_;
  game::PlayfieldVisuals visuals_;
};
} // namespace dnx
