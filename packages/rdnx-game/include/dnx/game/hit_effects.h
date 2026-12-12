#pragma once
#include "dnx/game/judgment.h"
#include "dnx/game/playfield_visuals.h"
#include "dnx/render/canvas.h"

namespace dnx::game {
enum class HitEffectLayer { Flash, Particles };
class HitEffects {
public:
  void draw(render::Canvas &renderer, const HitVisuals &visuals,
            std::span<const Note> notes, NoteSide side, RegionType region,
            const FieldLayout &layout, double now, double barTime, double rate,
            std::span<const NoteJudgment> judgments, HitEffectLayer layer,
            ParticleDetail detail = ParticleDetail::More) const;

private:
  mutable std::vector<render::Sprite> particles_;
};
} // namespace dnx::game
