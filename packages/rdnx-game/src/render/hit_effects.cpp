#include <algorithm>
#include <array>
#include <cstdint>

#include <dnx/game/playfield_renderer.h>

namespace dnx::game {
void HitEffects::prepare(render::Canvas &canvas, const Chart &chart,
                         const HitVisuals &visuals, ParticleDetail detail) {
  if (detail == ParticleDetail::Off) {
    return;
  }

  const auto warm = [&](const render::AnimationComposition &effect,
                        const Note &note) {
    renderer_.warm(canvas, effect,
                   render::AnimationContext::at(0)
                       .withWidth(note.width)
                       .withParticles(static_cast<int>(detail),
                                      static_cast<unsigned>(note.id) * 7919u));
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
  const bool left = side == NoteSide::Left;
  const bool mixer = mixerY.has_value();
  const std::size_t laneIndex = center ? 0 : 1;

  const auto flashFor =
      [&](Judgment result) -> const render::AnimationComposition & {
    return mixer ? visuals.mixerFlash
                 : visuals.flash[laneIndex][static_cast<std::size_t>(result)];
  };
  const auto burstFor =
      [&](Judgment result) -> const render::AnimationComposition & {
    return mixer ? visuals.mixer
                 : (result == Judgment::Good ? visuals.good
                                             : visuals.perfect)[laneIndex];
  };

  using field::pianoY;
  using field::sideX;
  const float sideWall = left ? canvas::mirrorX(sideX) : sideX;
  const render::Point laneScale{left ? -1.f : 1.f, 1.f};
  const auto centeredOrigin = [&](const Note &note) -> render::Point {
    const float start = noteStart(note, side), width = noteWidth(note, side);
    return center ? render::Point{start + width / 2, pianoY}
                  : render::Point{sideWall, start - width / 2};
  };
  const auto scaledWidth = [&](const render::AnimationComposition &comp,
                               float width) {
    return !mixer && comp.referenceWidth > 0 ? width / comp.referenceWidth
                                             : 1.f;
  };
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
      const auto &hit = burstFor(*state.result);
      if (age >= hit.maxParticleLife() || !hit.hasBurst(note.width)) {
        continue;
      }
    } else if (flashFor(*state.result).isFinished(age)) {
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
    const double age = (now - judgments[index].time) * barTime / rate;
    const float start = noteStart(note, side);
    const float width = noteWidth(note, side);
    const unsigned seed = static_cast<unsigned>(note.id) * 7919u;

    if (layer == HitEffectLayer::Flash) {
      const auto &comp = flashFor(result);
      renderer_.draw(renderer, comp,
                     render::AnimationContext::at(age)
                         .atOrigin(mixer ? render::Point{sideWall, *mixerY}
                                         : centeredOrigin(note))
                         .withScale(laneScale)
                         .withRotation(center ? 0.f : (left ? 90.f : -90.f))
                         .withWidth(note.width, scaledWidth(comp, width))
                         .withParticles(particleStep, seed));
      continue;
    }

    const auto &comp = burstFor(result);
    const float widthScale = scaledWidth(comp, width);
    renderer_.draw(
        renderer, comp,
        render::AnimationContext::at(age)
            .atOrigin(center ? render::Point{start + width / 2, pianoY}
                             : render::Point{sideWall, mixerY.value_or(start)})
            .withScale(laneScale)
            .withShapeScale(center ? render::Point{widthScale, 1.f}
                                   : render::Point{1.f, widthScale})
            .withWidth(note.width, widthScale)
            .withParticles(particleStep, seed));
  }

  if (layer != HitEffectLayer::Particles || mixer) {
    return;
  }

  const auto &holdComp = visuals.hold[laneIndex];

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
    const double age = (now - state.time) * barTime / rate;
    const double duration = (tail->time - state.time) * barTime / rate;
    const auto &tailState = judgments[tail - notes.begin()];
    if (tailState.result && *tailState.result != Judgment::Miss) {
      continue;
    }
    const bool interrupted = tailState.result.has_value();
    const double emitEnd =
        interrupted ? (tailState.time - state.time) * barTime / rate : duration;
    if (age < 0) {
      continue;
    }

    renderer_.draw(
        renderer, holdComp,
        render::AnimationContext::at(age)
            .withEmitEnd(emitEnd, interrupted)
            .atOrigin(centeredOrigin(note))
            .withScale(laneScale)
            .withShapeScale(center ? render::Point{note.width, 1.f}
                                   : render::Point{1.f, note.width * .5f})
            .withWidth(note.width)
            .withParticles(particleStep,
                           static_cast<unsigned>(note.id) * 104729u));
  }
}
} // namespace dnx::game
