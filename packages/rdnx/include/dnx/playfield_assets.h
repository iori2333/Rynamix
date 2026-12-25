#pragma once

#include <vector>

#include <dnx/animation_asset.h>
#include <dnx/game/playfield_visuals.h>

namespace dnx {
class ThemeLoader;

// Own the textures and animation assets behind a single theme's visual data.
class PlayfieldAssets {
public:
  void loadField(ThemeLoader &loader);
  void loadNotes(ThemeLoader &loader, bool chordCue = false);
  void loadHits(ThemeLoader &loader);
  const game::PlayfieldVisuals &visuals() const { return visuals_; }

private:
  render::TextureView keep(render::Texture image);
  render::AnimationComposition keep(AnimationAsset asset);
  std::vector<render::Texture> textures_;
  std::vector<AnimationAsset> animations_;
  game::PlayfieldVisuals visuals_;
};
} // namespace dnx
