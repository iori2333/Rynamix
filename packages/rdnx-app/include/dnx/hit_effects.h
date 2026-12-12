#pragma once
#include "dnx/judgment.h"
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
  struct Flash {
    AnimationClip clip;
    std::array<std::shared_ptr<Texture>, 3> images;
  };
  Flash flash_, mixerFlash_;
  std::array<ParticleProfile, 2> perfect_, good_, hold_;
  ParticleProfile mixer_;
};
} // namespace dnx
