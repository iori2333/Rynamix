#pragma once
#include "dnx/game/judgment.h"
#include "dnx/layout.h"
#include "dnx/particles.h"
#include "dnx/render.h"
#include "dnx/settings.h"
#include <array>
#include <span>
#include <vector>

namespace dnx {
struct GameplayTheme;
enum class HitEffectLayer { Flash, Particles };
class HitEffects {
public:
  void load(Renderer &renderer, const GameplayTheme &theme);
  void draw(Renderer &renderer, std::span<const Note> notes, NoteSide side,
            RegionType region, const Layout &layout, double now, double barTime,
            double rate, std::span<const NoteJudgment> judgments,
            HitEffectLayer layer,
            ParticleDetail detail = ParticleDetail::More) const;

private:
  mutable std::vector<render::Sprite> particles_;
  struct FlashSprite {
    std::shared_ptr<Texture> image;
    Point size{};
    float pianoYOffset = 0, padXOffset = 0;
  };
  struct Flash {
    render::AnimationClip clip;
    Point pivot{};
    float referenceWidth = 1, padYOffset = 0;
    std::array<FlashSprite, 3> sprites;
  };
  Flash flash_, mixerFlash_;
  std::array<ParticleAsset, 2> perfect_, good_, hold_;
  ParticleAsset mixer_;
};
} // namespace dnx
