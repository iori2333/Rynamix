#include "dnx/hit_effects.h"
#include "dnx/gameplay_theme.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace dnx {
void HitEffects::load(Renderer &renderer, const GameplayTheme &theme) {
  AnimationLoader loader(renderer);
  const auto readFlash = [&](const ResourceId &file, bool mixer) {
    const auto assets = loader.load(file);
    Flash flash;
    flash.clip = AnimationClip::read(assets.definition);
    if (flash.clip.loops() || flash.clip.duration() > 5)
      throw std::invalid_argument("invalid hit flash duration");
    flash.clip.track("scaleX");
    flash.clip.track("opacity");
    if (mixer) {
      flash.images.fill(assets.textures.at("mixer"));
    } else {
      flash.images = {assets.textures.at("perfect"), assets.textures.at("good"),
                      assets.textures.at("miss")};
    }
    return flash;
  };
  flash_ = theme.load("animations.flash.normal", [&](const ResourceId &file) {
    return readFlash(file, false);
  });
  mixerFlash_ =
      theme.load("animations.flash.mixer",
                 [&](const ResourceId &file) { return readFlash(file, true); });
  const auto loadPair = [&](const ResourceId &file) {
    const auto assets = loader.load(file);
    auto piano = ParticleProfile::read(assets);
    auto pad = piano;
    pad.readTransform(assets.definition.at("pad"));
    return std::array{std::move(piano), std::move(pad)};
  };
  perfect_ = theme.load("animations.hit.perfect", loadPair);
  good_ = theme.load("animations.hit.good", loadPair);
  hold_ = theme.load("animations.hit.hold", loadPair);
  mixer_ = theme.load("animations.hit.mixer", [&](const ResourceId &file) {
    return ParticleProfile::read(loader.load(file));
  });
  hold_[0].position = hold_[1].position = {0, 0, -150};
  auto &q = hold_[1].quaternion;
  const auto original = q;
  constexpr float halfRoot = .70710678118f;
  q = {halfRoot * (original[0] - original[1]),
       halfRoot * (original[0] + original[1]),
       halfRoot * (original[2] + original[3]),
       halfRoot * (original[3] - original[2])};
}

void HitEffects::draw(Renderer &renderer, std::span<const Note> notes,
                      NoteSide side, RegionType region, const Layout &layout,
                      double now, double barTime, double rate,
                      std::span<const NoteJudgment> judgments,
                      HitEffectLayer layer, ParticleDetail detail) const {
  if (layer == HitEffectLayer::Particles && detail == ParticleDetail::Off) {
    return;
  }
  const int particleStep = static_cast<int>(detail);
  const bool center = side == NoteSide::Center;
  const bool mixer = !center && region == RegionType::Mixer;
  const auto &effect = mixer ? mixerFlash_ : flash_;
  const auto &animation = effect.clip;
  const std::size_t profileIndex = center ? 0 : 1;
  const auto profileFor = [&](Judgment result) -> const ParticleProfile & {
    return mixer ? mixer_
                 : (result == Judgment::Good ? good_ : perfect_)[profileIndex];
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
    const double lifetime =
        layer == HitEffectLayer::Flash   ? animation.duration()
        : state.result == Judgment::Miss ? 0.
                                         : profileFor(*state.result).maxLife;
    if (age >= 0 && age < lifetime) {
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
  }
  for (std::size_t event = 0; event < activeCount; ++event) {
    const auto index = active[event];
    const auto &note = notes[index];
    const auto result = *judgments[index].result;
    const bool miss = result == Judgment::Miss;
    const bool mixerHit = mixer && !miss;
    const float age =
        static_cast<float>((now - judgments[index].time) * barTime / rate);
    const float start = noteStart(note, side, layout.pianoWidth());
    const float width = noteWidth(note, side, layout.pianoWidth());
    const float rootScale = mixer ? 1.f : width / 310.f;
    if (layer == HitEffectLayer::Flash) {
      const auto grade = static_cast<std::size_t>(result);
      const auto &image = *effect.images[grade];
      const auto &flash = layout.hitFlash;
      Point origin =
          center ? Point{start + width / 2, pianoY + flash.pianoYOffsets[grade]}
                 : Point{sideX + flash.padXOffsets[grade],
                         start + flash.padYOffset * rootScale};
      if (mixer) {
        origin = {sideX, mixerNoteCenter(note)};
      }
      Point size = mixerHit ? flash.mixerSize : flash.sizes[grade];
      size.x *= rootScale * animation.sample("scaleX", age);
      float rotation = center ? 0 : 90;
      if (side == NoteSide::Left) {
        origin.x = -origin.x;
        size.x = -size.x;
        rotation = -90;
      }
      renderer.drawWorldTexture(
          image, origin, size, mixerHit ? flash.mixerPivot : Point{.5f, 0},
          rotation,
          {1, 1, 1, std::clamp(animation.sample("opacity", age), 0.f, 1.f)});
      continue;
    }
    const auto &profile = profileFor(result);
    const Point emitter = center
                              ? Point{start + width / 2, pianoY}
                              : Point{side == NoteSide::Left ? -sideX : sideX,
                                      mixer ? mixerNoteCenter(note) : start};
    const Point scale =
        center ? Point{rootScale, 1}
               : Point{side == NoteSide::Left ? -1.f : 1.f, rootScale};
    const int count =
        mixer ? 20 : static_cast<int>(note.width * (center ? 20 : 10));
    SDL_SetTextureBlendMode(profile.texture->tex, SDL_BLENDMODE_ADD);
    for (int i = 0; i < count; i += particleStep) {
      profile.draw(renderer, age, static_cast<unsigned>(note.id) * 7919u + i,
                   emitter, scale);
    }
    SDL_SetTextureBlendMode(profile.texture->tex, SDL_BLENDMODE_BLEND);
  }
  if (layer != HitEffectLayer::Particles || mixer) {
    return;
  }
  const auto &holding = hold_[profileIndex];
  for (std::size_t index = 0; index < notes.size(); ++index) {
    const auto &note = notes[index];
    const auto &state = judgments[index];
    if (note.type != NoteType::Hold || !state.result ||
        *state.result == Judgment::Miss) {
      continue;
    }
    const auto tail = findNoteById(notes, note.subId);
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
      emissionDuration = std::max(0.f, resolutionAge + .5f);
      if (age < 0 || age > emissionDuration) {
        continue;
      }
    } else if (age < 0 || age > duration + holding.maxLife) {
      continue;
    }
    const float start = noteStart(note, side, layout.pianoWidth()),
                width = noteWidth(note, side, layout.pianoWidth());
    const float emission = note.width * (center ? 30.f : 15.f);
    const Point emitter =
        center
            ? Point{start + width / 2 - 37, pianoY}
            : Point{side == NoteSide::Left ? -sideX : sideX, start + width / 2};
    const Point scale =
        center ? Point{note.width, 1}
               : Point{side == NoteSide::Left ? -1.f : 1.f, note.width * .5f};
    const int firstParticle =
        static_cast<int>(std::max(0.f, age - holding.maxLife) * emission);
    const int lastParticle =
        static_cast<int>(std::min(age, emissionDuration) * emission);
    SDL_SetTextureBlendMode(holding.texture->tex, SDL_BLENDMODE_ADD);
    for (int i =
             ((firstParticle + particleStep - 1) / particleStep) * particleStep;
         i < lastParticle; i += particleStep) {
      holding.draw(renderer, age - i / emission,
                   static_cast<unsigned>(note.id) * 104729u + i, emitter,
                   scale);
    }
    SDL_SetTextureBlendMode(holding.texture->tex, SDL_BLENDMODE_BLEND);
  }
}
} // namespace dnx
