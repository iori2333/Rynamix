#include <algorithm>
#include <cmath>
#include <cstdint>

#include <dnx/game/playfield_renderer.h>

namespace dnx::game {
namespace {
void burst(std::vector<render::Sprite> &particles,
           const render::ParticleProfile &profile, const Note &note, int step,
           float age, render::Point emitter, render::Point scale,
           unsigned seedOffset = 0) {
  const int count = profile.burstCount(note.width);
  const auto seed = static_cast<unsigned>(note.id) * 7919u + seedOffset;
  particles.clear();
  for (int i = 0; i < count; i += step) {
    profile.append(particles, age, seed + i, emitter, scale);
  }
}
} // namespace

void HitEffects::prepare(render::Canvas &canvas, const Chart &chart,
                         const HitVisuals &visuals, ParticleDetail detail) {
  if (detail == ParticleDetail::Off) {
    return;
  }

  // Prime both possible grades without simulating input or touching the score.
  // Build the same seed cache and sprite buffers used by the first real burst.
  const auto warmLayer = [&](render::TextureView texture,
                             const render::ParticleProfile &profile,
                             const Note &note, unsigned seedOffset) {
    burst(particles_, profile, note, static_cast<int>(detail), 0, {}, {1, 1},
          seedOffset);
    // Submit the additive blend state on the actual output before gameplay.
    // Zero source contribution leaves every destination channel unchanged.
    for (auto &particle : particles_) {
      particle = {.origin = {0, 0}, .size = {1, 1}, .tint = {0, 0, 0, 0}};
    }
    canvas.sprites(texture, particles_, render::BlendMode::Add);
  };
  const auto warm = [&](const HitParticles &effect, const Note &note) {
    warmLayer(effect.texture, effect.profile, note, 0);
    for (std::size_t i = 0; i < effect.extraLayers.size(); ++i) {
      warmLayer(effect.extraLayers[i].texture, effect.extraLayers[i].profile,
                note, static_cast<unsigned>((i + 1) * 1009u));
    }
  };

  for (const auto side : noteSides) {
    const auto notes = notesFor(chart, side);
    if (notes.empty()) {
      continue;
    }
    const auto region =
        side == NoteSide::Left ? chart.leftRegion : chart.rightRegion;
    if (side != NoteSide::Center && region == RegionType::Mixer) {
      warm(visuals.mixer, notes.front());
    } else {
      const auto index = side == NoteSide::Center ? 0 : 1;
      warm(visuals.perfect[index], notes.front());
      warm(visuals.good[index], notes.front());
    }
  }

  particles_.clear();
}

void HitEffects::draw(render::Canvas &renderer, const HitVisuals &visuals,
                      std::span<const Note> notes, NoteSide side,
                      std::optional<float> mixerY, double now, double barTime,
                      double rate, std::span<const NoteJudgment> judgments,
                      HitEffectLayer layer, ParticleDetail detail) const {
  if (layer == HitEffectLayer::Particles && detail == ParticleDetail::Off) {
    return;
  }

  const int particleStep = static_cast<int>(detail);
  const bool center = side == NoteSide::Center;
  const bool mixer = mixerY.has_value();
  const auto &effect = mixer ? visuals.mixerFlash : visuals.flash;
  const auto &animation = effect.clip;
  const std::size_t profileIndex = center ? 0 : 1;
  const auto profileFor = [&](Judgment result) -> const HitParticles & {
    return mixer ? visuals.mixer
                 : (result == Judgment::Good ? visuals.good
                                             : visuals.perfect)[profileIndex];
  };
  using field::pianoY;
  using field::sideX;
  // Only the most recent 10/6 events can contribute. Keep that small ordered
  // set on the stack; equal times retain the original note-list order.
  const std::size_t capacity = center ? 10 : 6;
  std::array<std::size_t, 10> active;
  std::size_t activeCount = 0;

  for (std::size_t index = 0; index < notes.size(); ++index) {
    const auto &state = judgments[index];
    if (!state.result) {
      continue;
    }
    const auto &note = notes[index];
    // An expired Hold tail still counts in the score. Only an early tail
    // Miss represents a break that needs to flash at the judgment line.
    if (state.result == Judgment::Miss &&
        (mixer || (note.type == NoteType::Sub && state.time >= note.time))) {
      continue;
    }
    const double age = (now - state.time) * barTime / rate;
    if (age < 0) {
      continue;
    }
    if (layer == HitEffectLayer::Particles) {
      if (state.result == Judgment::Miss) {
        continue;
      }
      const auto &hit = profileFor(*state.result);
      if (age >= hit.maxLife() || !hit.hasBurst(note.width)) {
        continue;
      }
    } else if (age >= animation.duration()) {
      continue;
    }
    auto end = active.begin() + activeCount;
    auto position = std::upper_bound(
        active.begin(), end, state.time,
        [&](double time, std::size_t i) { return time < judgments[i].time; });
    if (activeCount == capacity) {
      if (position == active.begin()) {
        continue;
      }
      std::move(active.begin() + 1, position, active.begin());
      --position;
    } else {
      std::move_backward(position, end, end + 1);
      ++activeCount;
    }
    *position = index;
  }

  for (std::size_t event = 0; event < activeCount; ++event) {
    const auto index = active[event];
    const auto &note = notes[index];
    const auto result = *judgments[index].result;
    const float age =
        static_cast<float>((now - judgments[index].time) * barTime / rate);
    const float start = noteStart(note, side);
    const float width = noteWidth(note, side);
    if (layer == HitEffectLayer::Flash) {
      const auto &sprite = effect.sprites[static_cast<std::size_t>(result)];
      const float rootScale = mixer ? 1.f : width / effect.referenceWidth;
      Point origin;

      if (mixer) {
        origin = {sideX, *mixerY};
      } else if (center) {
        origin = {start + width / 2, pianoY + sprite.pianoYOffset};
      } else {
        origin = {sideX + sprite.padXOffset,
                  start + effect.padYOffset * rootScale};
      }

      Point size = sprite.size;
      size.x *= rootScale * animation.sample("scaleX", age);
      float rotation = center ? 0 : -90;

      if (side == NoteSide::Left) {
        origin.x = canvas::mirrorX(origin.x);
        size.x = -size.x;
        rotation = 90;
      }

      renderer.sprite(
          sprite.image,
          {{origin.x, origin.y},
           {size.x, size.y},
           {effect.pivot.x, effect.pivot.y},
           rotation,
           {1, 1, 1, std::clamp(animation.sample("opacity", age), 0.f, 1.f)}});
      continue;
    }
    const auto &hitEffect = profileFor(result);
    const render::Point emitter =
        center ? render::Point{start + width / 2, pianoY}
               : render::Point{side == NoteSide::Left ? canvas::mirrorX(sideX)
                                                      : sideX,
                               mixerY.value_or(start)};
    const auto drawBurstLayer = [&](render::TextureView texture,
                                    const render::ParticleProfile &profile,
                                    unsigned seedOffset) {
      if (age >= profile.maxLife || !profile.burstCount(note.width)) {
        return;
      }
      const float rootScale = !mixer && profile.referenceWidth > 0
                                  ? width / profile.referenceWidth
                                  : 1.f;
      const render::Point scale =
          center
              ? render::Point{rootScale, 1}
              : render::Point{side == NoteSide::Left ? -1.f : 1.f, rootScale};
      burst(particles_, profile, note, particleStep, age, emitter, scale,
            seedOffset);
      renderer.sprites(texture, particles_, render::BlendMode::Add);
    };

    for (std::size_t i = 0; i < hitEffect.extraLayers.size(); ++i) {
      const auto &extra = hitEffect.extraLayers[i];
      if (extra.order < 0) {
        drawBurstLayer(extra.texture, extra.profile,
                       static_cast<unsigned>((i + 1) * 1009u));
      }
    }
    drawBurstLayer(hitEffect.texture, hitEffect.profile, 0);
    for (std::size_t i = 0; i < hitEffect.extraLayers.size(); ++i) {
      const auto &extra = hitEffect.extraLayers[i];
      if (extra.order >= 0) {
        drawBurstLayer(extra.texture, extra.profile,
                       static_cast<unsigned>((i + 1) * 1009u));
      }
    }
  }

  if (layer != HitEffectLayer::Particles || mixer) {
    return;
  }

  const auto &holdEffect = visuals.hold[profileIndex];

  for (std::size_t index = 0; index < notes.size(); ++index) {
    const auto &note = notes[index];
    const auto &state = judgments[index];
    if (note.type != NoteType::Hold || !state.result ||
        *state.result == Judgment::Miss) {
      continue;
    }
    const auto tail = findNoteById(notes, note.subId);
    if (tail == notes.end()) {
      continue;
    }
    const float age = static_cast<float>((now - state.time) * barTime / rate);
    const float duration =
        static_cast<float>((tail->time - state.time) * barTime / rate);
    const auto &tailState = judgments[tail - notes.begin()];
    if (tailState.result && *tailState.result != Judgment::Miss) {
      continue;
    }
    const float start = noteStart(note, side), width = noteWidth(note, side);
    const render::Point emitter =
        center ? render::Point{start + width / 2, pianoY}
               : render::Point{side == NoteSide::Left ? canvas::mirrorX(sideX)
                                                      : sideX,
                               start - width / 2};
    const render::Point scale =
        center ? render::Point{note.width, 1}
               : render::Point{side == NoteSide::Left ? -1.f : 1.f,
                               note.width * .5f};

    const auto drawHoldLayer = [&](render::TextureView texture,
                                   const render::ParticleProfile &holding,
                                   unsigned seedOffset) {
      float emissionDuration = duration;
      if (tailState.result) {
        const float resolutionAge =
            static_cast<float>((tailState.time - state.time) * barTime / rate);
        emissionDuration =
            std::max(0.f, resolutionAge + holding.releaseDuration);
        if (age < 0 || age > emissionDuration) {
          return;
        }
      } else if (age < 0 || age > duration + holding.maxLife) {
        return;
      }
      const float emission = holding.emissionRate(note.width);
      if (emission <= 0) {
        return;
      }
      const auto lastParticle =
          static_cast<std::int64_t>(std::min(age, emissionDuration) * emission);
      // Bound the live window even for long lifetimes and very wide notes.
      const auto firstParticle =
          std::max(static_cast<std::int64_t>(
                       std::max(0.f, age - holding.maxLife) * emission),
                   lastParticle - render::ParticleProfile::maxParticles);
      particles_.clear();
      for (auto i = ((firstParticle + particleStep - 1) / particleStep) *
                    particleStep;
           i < lastParticle; i += particleStep) {
        holding.append(particles_, age - static_cast<float>(i) / emission,
                       static_cast<unsigned>(note.id) * 104729u +
                           static_cast<unsigned>(i) + seedOffset,
                       emitter, scale);
      }
      renderer.sprites(texture, particles_, render::BlendMode::Add);
    };

    for (std::size_t i = 0; i < holdEffect.extraLayers.size(); ++i) {
      const auto &extra = holdEffect.extraLayers[i];
      if (extra.order < 0) {
        drawHoldLayer(extra.texture, extra.profile,
                      static_cast<unsigned>((i + 1) * 1009u));
      }
    }
    drawHoldLayer(holdEffect.texture, holdEffect.profile, 0);
    for (std::size_t i = 0; i < holdEffect.extraLayers.size(); ++i) {
      const auto &extra = holdEffect.extraLayers[i];
      if (extra.order >= 0) {
        drawHoldLayer(extra.texture, extra.profile,
                      static_cast<unsigned>((i + 1) * 1009u));
      }
    }
  }
}
} // namespace dnx::game
