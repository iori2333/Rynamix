#pragma once
#include <array>
#include <span>
#include <vector>
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/particles.h"
#include "dnx/judgment.h"
#include "dnx/settings.h"

namespace dnx {
enum class HitEffectLayer { Flash, Particles };
class HitEffects {
public:
    void load(Renderer& renderer);
    void draw(Renderer& renderer, std::span<const Note> notes, NoteSide side, RegionType region,
              const Layout& layout, double now, double barTime, double rate, std::span<const NoteJudgment> judgments, HitEffectLayer layer,ParticleDetail detail=ParticleDetail::More) const;
private:
    std::array<Texture, 3> flashes_;
    Texture mixerFlash_, particle_;
    std::array<ParticleProfile, 7> particles_;
};
}
