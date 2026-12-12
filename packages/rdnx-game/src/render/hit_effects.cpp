#include "dnx/game/hit_effects.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace dnx::game {
void HitEffects::draw(render::Canvas &renderer, const HitVisuals &visuals,
                      std::span<const Note> notes, NoteSide side,
                      RegionType region, const FieldLayout &layout, double now,
                      double barTime, double rate,
                      std::span<const NoteJudgment> judgments,
                      HitEffectLayer layer, ParticleDetail detail) const {
  if (layer == HitEffectLayer::Particles && detail == ParticleDetail::Off) {
    return;
  }
  const int particleStep = static_cast<int>(detail);
  const bool center = side == NoteSide::Center;
  const bool mixer = !center && region == RegionType::Mixer;
  const auto &effect = mixer ? visuals.mixerFlash : visuals.flash;
  const auto &animation = effect.clip;
  const std::size_t profileIndex = center ? 0 : 1;
  const auto profileFor = [&](Judgment result) -> const HitParticles & {
    return mixer ? visuals.mixer
                 : (result == Judgment::Good ? visuals.good
                                             : visuals.perfect)[profileIndex];
  };
  const float pianoY = layout.pianoLine.center.y;
  const float sideX = layout.sideLine.center.x;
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
    if (age < 0)
      continue;
    if (layer == HitEffectLayer::Particles) {
      if (state.result == Judgment::Miss)
        continue;
      const auto &profile = profileFor(*state.result).profile;
      if (age >= profile.maxLife || !profile.burstCount(note.width))
        continue;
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
    const float start = noteStart(note, side, layout.pianoWidth);
    const float width = noteWidth(note, side, layout.pianoWidth);
    if (layer == HitEffectLayer::Flash) {
      const auto &sprite = effect.sprites[static_cast<std::size_t>(result)];
      const float rootScale = mixer ? 1.f : width / effect.referenceWidth;
      Point origin;
      if (mixer)
        origin = {sideX, mixerNoteCenter(note)};
      else if (center)
        origin = {start + width / 2, pianoY + sprite.pianoYOffset};
      else
        origin = {sideX + sprite.padXOffset,
                  start + effect.padYOffset * rootScale};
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
    const auto &effect = profileFor(result);
    const auto &profile = effect.profile;
    const float rootScale = !mixer && profile.referenceWidth > 0
                                ? width / profile.referenceWidth
                                : 1.f;
    const render::Point emitter =
        center ? render::Point{start + width / 2, pianoY}
               : render::Point{side == NoteSide::Left ? canvas::mirrorX(sideX)
                                                      : sideX,
                               mixer ? mixerNoteCenter(note) : start};
    const render::Point scale =
        center ? render::Point{rootScale, 1}
               : render::Point{side == NoteSide::Left ? -1.f : 1.f, rootScale};
    const int count = profile.burstCount(note.width);
    particles_.clear();
    for (int i = 0; i < count; i += particleStep) {
      profile.append(particles_, age,
                     static_cast<unsigned>(note.id) * 7919u + i, emitter,
                     scale);
    }
    renderer.sprites(effect.texture, particles_, render::BlendMode::Add);
  }
  if (layer != HitEffectLayer::Particles || mixer) {
    return;
  }
  const auto &holding = visuals.hold[profileIndex].profile;
  for (std::size_t index = 0; index < notes.size(); ++index) {
    const auto &note = notes[index];
    const auto &state = judgments[index];
    if (note.type != NoteType::Hold || !state.result ||
        *state.result == Judgment::Miss) {
      continue;
    }
    const auto tail = findNoteById(notes, note.subId);
    if (tail == notes.end())
      continue;
    const float age = static_cast<float>((now - state.time) * barTime / rate);
    const float duration =
        static_cast<float>((tail->time - state.time) * barTime / rate);
    float emissionDuration = duration;
    const auto &tailState = judgments[tail - notes.begin()];
    if (tailState.result) {
      if (*tailState.result != Judgment::Miss) {
        continue;
      }
      const float resolutionAge =
          static_cast<float>((tailState.time - state.time) * barTime / rate);
      emissionDuration = std::max(0.f, resolutionAge + holding.releaseDuration);
      if (age < 0 || age > emissionDuration) {
        continue;
      }
    } else if (age < 0 || age > duration + holding.maxLife) {
      continue;
    }
    const float start = noteStart(note, side, layout.pianoWidth),
                width = noteWidth(note, side, layout.pianoWidth);
    const float emission = holding.emissionRate(note.width);
    if (emission <= 0)
      continue;
    const render::Point emitter =
        center ? render::Point{start + width / 2, pianoY}
               : render::Point{side == NoteSide::Left ? canvas::mirrorX(sideX)
                                                      : sideX,
                               start - width / 2};
    const render::Point scale =
        center ? render::Point{note.width, 1}
               : render::Point{side == NoteSide::Left ? -1.f : 1.f,
                               note.width * .5f};
    const auto lastParticle =
        static_cast<std::int64_t>(std::min(age, emissionDuration) * emission);
    // Bound the live window even for long lifetimes and very wide notes.
    const auto firstParticle =
        std::max(static_cast<std::int64_t>(
                     std::max(0.f, age - holding.maxLife) * emission),
                 lastParticle - render::ParticleProfile::maxParticles);
    particles_.clear();
    for (auto i =
             ((firstParticle + particleStep - 1) / particleStep) * particleStep;
         i < lastParticle; i += particleStep) {
      holding.append(particles_, age - static_cast<float>(i) / emission,
                     static_cast<unsigned>(note.id) * 104729u +
                         static_cast<unsigned>(i),
                     emitter, scale);
    }
    renderer.sprites(visuals.hold[profileIndex].texture, particles_,
                     render::BlendMode::Add);
  }
}
} // namespace dnx::game
