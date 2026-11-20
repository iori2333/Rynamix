#include "dnx/hit_effects.h"
#include "dnx/json.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <random>

namespace dnx {
void HitEffects::load(Renderer &renderer) {
  auto load = [&](const char *name) {
    return renderer.loadImage(gameAssets / "images/hud" / name);
  };
  flashes_[0] = load("_mp_noteEffect_P.png");
  flashes_[1] = load("_mp_noteEffect_G.png");
  flashes_[2] = load("_mp_noteEffect_M.png");
  mixerFlash_ = load("_mp_noteEffect_Mixer.png");
  particle_ = load("_mp_note_effect_particle.png");
  const auto profiles = readJson(gameAssets / "data/hud" / "effects.json");
  std::size_t index = 0;
  for (const auto name : {"piano", "pad", "mixer", "pianoHold", "padHold",
                          "pianoGood", "padGood"}) {
    particles_[index++] = ParticleProfile::read(profiles.at(name));
  }
  particles_[3].position = particles_[4].position = {0, 0, -150};
  auto &q = particles_[4].quaternion;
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
    const double lifetime = mixer ? .5 : .4;
    const double age = (now - state.time) * barTime / rate;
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
    const bool good = result == Judgment::Good;
    const bool mixerHit = mixer && !miss;
    const float lifetime = mixerHit ? .5f : .4f;
    const float age =
        static_cast<float>((now - judgments[index].time) * barTime / rate);
    const float start = noteStart(note, side, layout.pianoWidth());
    const float width = noteWidth(note, side, layout.pianoWidth());
    const float rootScale = mixer ? 1.f : width / 310.f;
    const float t = age / lifetime;
    const float shrink = mixer ? 1.f : std::lerp(1.f, .6f, t * t);
    if (layer == HitEffectLayer::Flash) {
      const auto &image =
          mixerHit ? mixerFlash_ : flashes_[static_cast<std::size_t>(result)];
      const auto rootPath = center ? (miss   ? "PianoEffectMiss"
                                      : good ? "PianoEffectGood"
                                             : "PianoEffectPerfect")
                                   : (miss   ? "PadEffectMiss"
                                      : good ? "PadEffectGood"
                                             : "PadEffectPerfect");
      const auto child = center
                             ? (miss ? "_mp_noteMiss" : "_mp_notes_HitEffect")
                             : "_mp_notePerfect";
      const auto &node = layout.node(
          mixerHit ? "MixerEffect" : std::format("{}/{}", rootPath, child));
      const auto &root = layout.node(mixerHit ? "MixerEffect" : rootPath);
      const auto &sprite = node.sprite.value();
      Point origin =
          center ? Point{start + width / 2, -400 + node.worldY - root.worldY}
                 : Point{850 + node.worldX - root.worldX,
                         start + (node.worldY - root.worldY) * rootScale};
      if (mixer) {
        origin = {850, mixerNoteCenter(note)};
      }
      Point size{sprite.size.x * rootScale * shrink, sprite.size.y};
      float rotation = center ? 0 : 90;
      if (side == NoteSide::Left) {
        origin.x = -origin.x;
        size.x = -size.x;
        rotation = -90;
      }
      renderer.drawWorldTexture(image, origin, size, sprite.pivot, rotation,
                                {1, 1, 1, 1 - t * t});
      continue;
    }
    if (miss) {
      continue;
    }
    const auto &profile = particles_[mixer    ? 2
                                     : center ? (good ? 5 : 0)
                                              : (good ? 6 : 1)];
    const Point emitter = center
                              ? Point{start + width / 2, -400}
                              : Point{side == NoteSide::Left ? -850.f : 850.f,
                                      mixer ? mixerNoteCenter(note) : start};
    const Point scale =
        center ? Point{rootScale, 1}
               : Point{side == NoteSide::Left ? -1.f : 1.f, rootScale};
    const int count =
        mixer ? 20 : static_cast<int>(note.width * (center ? 20 : 10));
    SDL_SetTextureBlendMode(particle_.tex, SDL_BLENDMODE_ADD);
    for (int i = 0; i < count; i += particleStep) {
      profile.draw(renderer, particle_, age,
                   static_cast<unsigned>(note.id) * 7919u + i, emitter, scale);
    }
    SDL_SetTextureBlendMode(particle_.tex, SDL_BLENDMODE_BLEND);
  }
  if (layer != HitEffectLayer::Particles || mixer) {
    return;
  }
  const auto &holding = particles_[center ? 3 : 4];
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
            ? Point{start + width / 2 - 37, -400}
            : Point{side == NoteSide::Left ? -850.f : 850.f, start + width / 2};
    const Point scale =
        center ? Point{note.width, 1}
               : Point{side == NoteSide::Left ? -1.f : 1.f, note.width * .5f};
    const int firstParticle =
        static_cast<int>(std::max(0.f, age - holding.maxLife) * emission);
    const int lastParticle =
        static_cast<int>(std::min(age, emissionDuration) * emission);
    SDL_SetTextureBlendMode(particle_.tex, SDL_BLENDMODE_ADD);
    for (int i =
             ((firstParticle + particleStep - 1) / particleStep) * particleStep;
         i < lastParticle; i += particleStep) {
      holding.draw(renderer, particle_, age - i / emission,
                   static_cast<unsigned>(note.id) * 104729u + i, emitter,
                   scale);
    }
    SDL_SetTextureBlendMode(particle_.tex, SDL_BLENDMODE_BLEND);
  }
}
} // namespace dnx
