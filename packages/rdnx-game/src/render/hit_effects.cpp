#include <algorithm>
#include <array>
#include <cstdint>

#include <dnx/game/playfield_renderer.h>
#include "active_pool.h"

namespace dnx::game {
void HitEffects::prepareChart(const Chart &chart) {
  constexpr std::size_t blockSize = 64;
  for (const auto side : noteSides) {
    auto &lane = lanes_[static_cast<std::size_t>(side)];
    const auto notes = notesFor(chart, side);
    lane.noteData = notes.data();
    lane.noteCount = notes.size();
    lane.blocks.clear();
    lane.holds.clear();
    lane.holdBlocks.clear();
    if (notes.empty()) {
      continue;
    }

    // Precompute Hold head->tail pairs and map each Sub note to its head time
    // so early Hold tail breaks are always covered by block time bounds.
    std::vector<float> effectiveMin(notes.size());
    for (std::size_t i = 0; i < notes.size(); ++i) {
      effectiveMin[i] = notes[i].time;
    }
    for (std::size_t i = 0; i < notes.size(); ++i) {
      if (notes[i].type != NoteType::Hold) {
        continue;
      }
      const auto tail = findNoteById(notes, notes[i].subId);
      if (tail == notes.end()) {
        continue;
      }
      const auto tailIndex = static_cast<std::size_t>(tail - notes.begin());
      lane.holds.push_back({i, tailIndex});
      effectiveMin[tailIndex] =
          std::min(effectiveMin[tailIndex], notes[i].time);
    }

    for (std::size_t first = 0; first < notes.size(); first += blockSize) {
      const auto count = std::min(blockSize, notes.size() - first);
      float minTime = effectiveMin[first];
      float maxTime = notes[first].time;
      for (std::size_t k = 1; k < count; ++k) {
        minTime = std::min(minTime, effectiveMin[first + k]);
        maxTime = std::max(maxTime, notes[first + k].time);
      }
      lane.blocks.push_back({first, count, minTime, maxTime});
    }

    for (std::size_t first = 0; first < lane.holds.size(); first += blockSize) {
      const auto count = std::min(blockSize, lane.holds.size() - first);
      const auto &firstHold = lane.holds[first];
      float minStart = notes[firstHold.head].time;
      float maxEnd =
          std::max(notes[firstHold.head].time, notes[firstHold.tail].time);
      for (std::size_t k = 1; k < count; ++k) {
        const auto &hold = lane.holds[first + k];
        minStart = std::min(minStart, notes[hold.head].time);
        maxEnd =
            std::max({maxEnd, notes[hold.head].time, notes[hold.tail].time});
      }
      lane.holdBlocks.push_back({first, count, minStart, maxEnd});
    }
  }
}

void HitEffects::prepare(render::Canvas &canvas, const Chart &chart,
                         const HitVisuals &visuals, ParticleDetail detail) {
  prepareChart(chart);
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
    if (side != NoteSide::Center &&
        chart.laneEverRegion(side, RegionType::Mixer)) {
      warm(visuals.mixer, notes.front());
    }
    if (side == NoteSide::Center ||
        chart.laneEverRegion(side, RegionType::Pad)) {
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
                      HitEffectLayer layer, ParticleDetail detail,
                      const Chart *chart) const {
  if (layer == HitEffectLayer::Particles && detail == ParticleDetail::Off) {
    return;
  }

  const int particleStep = static_cast<int>(detail);
  const bool center = side == NoteSide::Center;
  const bool left = side == NoteSide::Left;
  const bool hasDynamicRegions = chart && chart->laneHasMixedModes(side);
  const auto noteIsMixer = [&](const Note &note) -> bool {
    if (center || !mixerY.has_value()) {
      return false;
    }
    if (hasDynamicRegions) {
      return note.type == NoteType::Chain;
    }
    return true;
  };
  const bool laneStaticMixer = !hasDynamicRegions && mixerY.has_value();
  const std::size_t laneIndex = center ? 0 : 1;

  const auto flashFor =
      [&](Judgment result,
          bool isMixer) -> const render::AnimationComposition & {
    return isMixer ? visuals.mixerFlash
                   : visuals.flash[laneIndex][static_cast<std::size_t>(result)];
  };
  const auto burstFor =
      [&](Judgment result,
          bool isMixer) -> const render::AnimationComposition & {
    return isMixer ? visuals.mixer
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
                               float width, bool isMixer) {
    return !isMixer && comp.referenceWidth > 0 ? width / comp.referenceWidth
                                               : 1.f;
  };
  const auto batchScope = renderer_.batch(renderer);
  ActiveSlotPool<std::size_t, 10> active(center ? 10 : 6);

  const auto consider = [&](std::size_t index) {
    const auto &state = judgments[index];
    if (!state.result) {
      return;
    }
    const auto &note = notes[index];
    const bool isMixer = noteIsMixer(note);
    // An expired Hold tail still counts in the score. Only an early tail
    // Miss represents a break that needs to flash at the judgment line.
    if (state.result == Judgment::Miss &&
        (isMixer || (note.type == NoteType::Sub && state.time >= note.time))) {
      return;
    }
    const double age = (now - state.time) * barTime / rate;
    if (age < 0) {
      return;
    }
    if (layer == HitEffectLayer::Particles) {
      if (state.result == Judgment::Miss) {
        return;
      }
      const auto &hit = burstFor(*state.result, isMixer);
      if (age >= hit.maxParticleLife() || !hit.hasBurst(note.width)) {
        return;
      }
    } else if (flashFor(*state.result, isMixer).isFinished(age)) {
      return;
    }
    active.insert(state.time, index);
  };

  const auto &lane = lanes_[static_cast<std::size_t>(side)];
  const bool prepared = lane.noteData == notes.data() &&
                        lane.noteCount == notes.size() && !lane.blocks.empty();
  if (prepared && barTime > 0 && rate > 0) {
    double maxEffectSec = 0;
    const bool mayBeMixer =
        laneStaticMixer || (hasDynamicRegions && mixerY.has_value());
    const bool mayBePad = !laneStaticMixer || hasDynamicRegions;
    if (layer == HitEffectLayer::Particles) {
      if (mayBeMixer) {
        maxEffectSec =
            std::max<double>(maxEffectSec, visuals.mixer.maxParticleLife());
      }
      if (mayBePad) {
        maxEffectSec = std::max<double>(
            {maxEffectSec,
             static_cast<double>(visuals.perfect[laneIndex].maxParticleLife()),
             static_cast<double>(visuals.good[laneIndex].maxParticleLife())});
      }
    } else {
      if (mayBeMixer) {
        maxEffectSec =
            std::max<double>(maxEffectSec, visuals.mixerFlash.duration);
      }
      if (mayBePad) {
        for (const auto &comp : visuals.flash[laneIndex]) {
          maxEffectSec = std::max<double>(maxEffectSec, comp.duration);
        }
      }
    }
    // Pad by 1 second in bars to cover judgment windows before/after note time.
    const double padBars = 1.0 * rate / barTime;
    const double earliestBar = now - maxEffectSec * rate / barTime - padBars;
    const double latestBar = now + padBars;
    for (const auto &block : lane.blocks) {
      if (block.maxTime < earliestBar || block.minTime > latestBar) {
        continue;
      }
      for (std::size_t i = block.first; i < block.first + block.count; ++i) {
        consider(i);
      }
    }
  } else {
    for (std::size_t index = 0; index < notes.size(); ++index) {
      consider(index);
    }
  }

  for (const auto &entry : active.entries()) {
    const auto index = entry.value;
    const auto &note = notes[index];
    const bool isMixer = noteIsMixer(note);
    const auto result = *judgments[index].result;
    const double age = (now - judgments[index].time) * barTime / rate;
    const float start = noteStart(note, side);
    const float width = noteWidth(note, side);
    const unsigned seed = static_cast<unsigned>(note.id) * 7919u;

    if (layer == HitEffectLayer::Flash) {
      const auto &comp = flashFor(result, isMixer);
      renderer_.draw(
          renderer, comp,
          render::AnimationContext::at(age)
              .atOrigin(isMixer ? render::Point{sideWall, *mixerY}
                                : centeredOrigin(note))
              .withScale(laneScale)
              .withRotation(center ? 0.f : (left ? 90.f : -90.f))
              .withWidth(note.width, scaledWidth(comp, width, isMixer))
              .withParticles(particleStep, seed));
      continue;
    }

    const auto &comp = burstFor(result, isMixer);
    const float widthScale = scaledWidth(comp, width, isMixer);
    renderer_.draw(
        renderer, comp,
        render::AnimationContext::at(age)
            .atOrigin(center
                          ? render::Point{start + width / 2, pianoY}
                          : render::Point{sideWall, isMixer ? *mixerY : start})
            .withScale(laneScale)
            .withShapeScale(center ? render::Point{widthScale, 1.f}
                                   : render::Point{1.f, widthScale})
            .withWidth(note.width, widthScale)
            .withParticles(particleStep, seed));
  }

  if (layer != HitEffectLayer::Particles || laneStaticMixer) {
    return;
  }

  const auto &holdComp = visuals.hold[laneIndex];
  const double maxHoldRelease = holdComp.maxReleaseDuration();
  const double maxHoldLife = holdComp.maxParticleLife();
  ActiveSlotPool<HoldPair, 8> activeHolds(center ? 8 : 4);

  const auto considerHold = [&](std::size_t index, std::size_t tailIndex) {
    const auto &state = judgments[index];
    if (!state.result || *state.result == Judgment::Miss) {
      return;
    }
    const double age = (now - state.time) * barTime / rate;
    if (age < 0) {
      return;
    }
    const auto &tailState = judgments[tailIndex];
    if (tailState.result && *tailState.result != Judgment::Miss) {
      return;
    }
    const bool interrupted = tailState.result.has_value();
    const double emitEnd =
        ((interrupted ? tailState.time : notes[tailIndex].time) - state.time) *
        barTime / rate;
    const double cutoff = std::max(0.0, emitEnd + maxHoldRelease);
    if (interrupted ? (age > cutoff) : (age > cutoff + maxHoldLife)) {
      return;
    }
    activeHolds.insert(state.time, {index, tailIndex});
  };

  if (prepared && barTime > 0 && rate > 0) {
    const double padBars = 1.0 * rate / barTime;
    const double earliestEndBar =
        now - (maxHoldRelease + maxHoldLife) * rate / barTime - padBars;
    const double latestStartBar = now + padBars;
    for (const auto &block : lane.holdBlocks) {
      if (block.maxEnd < earliestEndBar || block.minStart > latestStartBar) {
        continue;
      }
      for (std::size_t i = block.first; i < block.first + block.count; ++i) {
        considerHold(lane.holds[i].head, lane.holds[i].tail);
      }
    }
  } else if (prepared) {
    for (const auto &pair : lane.holds) {
      considerHold(pair.head, pair.tail);
    }
  } else {
    for (std::size_t index = 0; index < notes.size(); ++index) {
      if (notes[index].type != NoteType::Hold) {
        continue;
      }
      const auto tail = findNoteById(notes, notes[index].subId);
      if (tail != notes.end()) {
        considerHold(index, static_cast<std::size_t>(tail - notes.begin()));
      }
    }
  }

  for (const auto &entry : activeHolds.entries()) {
    const auto [index, tailIndex] = entry.value;
    const auto &note = notes[index];
    const auto &state = judgments[index];
    const auto &tailState = judgments[tailIndex];
    const double age = (now - state.time) * barTime / rate;
    const bool interrupted = tailState.result.has_value();
    const double emitEnd =
        ((interrupted ? tailState.time : notes[tailIndex].time) - state.time) *
        barTime / rate;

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
