#include "dnx/game/note_renderer.h"
#include "strip.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace dnx::game {
namespace {
constexpr double maxHoldMissSeconds = 1;
render::Color sampleTint(const render::AnimationClip &clip, double elapsed) {
  const double time = clip.localTime(elapsed);
  render::Color tint{1, 1, 1, 1};
  for (const auto &[name, track] : clip.tracks()) {
    // Hermite slopes may overshoot even when all keys are within bounds.
    const float value = track.sample(time);
    if (!std::isfinite(value))
      continue;
    if (name == "opacity")
      tint.a = std::clamp(value, 0.f, 1.f);
    else if (name == "color.r")
      tint.r = std::clamp(value, 0.f, 16.f);
    else if (name == "color.g")
      tint.g = std::clamp(value, 0.f, 16.f);
    else if (name == "color.b")
      tint.b = std::clamp(value, 0.f, 16.f);
  }
  return tint;
}

struct NoteCanvas {
  render::Canvas &renderer;
  Point origin;
  NoteSide side;
  float span;

  void draw(const render::TextureView &texture, float left, float right,
            float top, float bottom, render::Color tint,
            std::optional<float> repeats = {}) const {
    // Keep the signed endpoints, including a reversed middle on narrow notes.
    const float start = std::clamp(left, 0.f, span);
    const float end = std::clamp(right, 0.f, span);
    if (start == end || bottom <= top)
      return;
    const float u0 = (start - left) / (right - left);
    const float u1 = (end - left) / (right - left);
    drawStripPart(renderer, texture, side, origin, {start, top}, {end, bottom},
                  tint, {u0, 0, u1 - u0, repeats.value_or(1)},
                  repeats ? render::AddressMode::Repeat
                          : render::AddressMode::Clamp);
  }
};
} // namespace
// Keep chart order even for imported charts with non-monotonic note times.
// Each block covers its longest Hold so seeking past a head cannot hide its
// tail.
void NoteRenderer::prepareLane(NoteSide side, std::span<const Note> notes) {
  auto &lane = lanes_[static_cast<std::size_t>(side)];
  for (auto &layer : lane) {
    layer.entries.clear();
    layer.blocks.clear();
  }
  constexpr std::size_t blockSize = 64;
  for (std::size_t i = 0; i < notes.size(); ++i) {
    const auto &note = notes[i];
    if (note.type == NoteType::Sub || note.type == NoteType::Bar)
      continue;
    const bool hold = note.type == NoteType::Hold;
    auto &layer = lane[static_cast<std::size_t>(hold ? NoteLayer::Hold
                                                     : NoteLayer::Regular)];
    std::size_t tail = i;
    if (hold) {
      const auto it = findNoteById(notes, note.subId);
      if (it == notes.end())
        continue;
      tail = static_cast<std::size_t>(it - notes.begin());
    }
    if (layer.entries.size() % blockSize == 0)
      layer.blocks.push_back(
          {layer.entries.size(), 0, note.time, notes[tail].time});
    auto &block = layer.blocks.back();
    block.start = std::min(block.start, note.time);
    block.end = std::max(block.end, notes[tail].time);
    ++block.count;
    layer.entries.push_back({i, tail});
  }
}

void NoteRenderer::prepareMeasureGuides(const Chart &chart) {
  measureGuideTimes_.clear();
  for (const auto *notes :
       {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
    for (const auto &note : *notes) {
      if (note.type == NoteType::Bar && std::isfinite(note.time)) {
        measureGuideTimes_.push_back(note.time);
      }
    }
  }
  std::ranges::sort(measureGuideTimes_);
  const auto duplicates = std::ranges::unique(measureGuideTimes_);
  measureGuideTimes_.erase(duplicates.begin(), duplicates.end());
}

void NoteRenderer::drawMeasureGuides(render::Canvas &renderer,
                                     const FieldLayout &layout, LineEdges edges,
                                     const Chart &chart, double now,
                                     ScrollTiming timing,
                                     double lastNote) const {
  if (!(timing.rate > 0) || !std::isfinite(timing.rate) || !std::isfinite(now))
    return;
  const auto piano = layout.movement(NoteSide::Center, timing);
  const auto side = layout.movement(NoteSide::Right, timing);
  const double visibleEnd = now + timing.travelBars();
  const bool showLeft = chart.leftRegion != RegionType::None;
  const bool showRight = chart.rightRegion != RegionType::None;
  const float pianoLeft =
      showLeft ? std::max(0.f, std::ceil(canvas::mirrorX(edges.sideInnerX)))
               : 0.f;
  const float pianoRight =
      showRight ? std::min(float(canvas::width), std::floor(edges.sideInnerX))
                : canvas::width;
  const float sideTop = layout.sideLine.center.y - layout.sideLine.size.y / 2;
  const float sideHeight = edges.pianoTop - sideTop;
  constexpr float thickness = 4.5f, maxAlpha = 128.f;
  const auto draw = [&](double time) {
    const float y = piano.at(time, now, 0).y;
    const float approach = (y - piano.start.y) / (piano.end.y - piano.start.y);
    const auto opacity =
        std::clamp(std::min(approach * 6.f, (1.f - approach) * 12.f), 0.f, 1.f);
    const render::Color color{1, 1, 1, opacity * maxAlpha / 255.f};
    renderer.fillRect(
        {pianoLeft, y - thickness / 2, pianoRight - pianoLeft, thickness},
        color);
    const float sideX = side.at(time, now, 0).x;
    if (showLeft) {
      renderer.fillRect({canvas::mirrorX(sideX) - thickness / 2, sideTop,
                         thickness, sideHeight},
                        color);
    }
    if (showRight) {
      renderer.fillRect({sideX - thickness / 2, sideTop, thickness, sideHeight},
                        color);
    }
  };
  if (measureGuideTimes_.empty()) {
    const double end = std::min(visibleEnd, lastNote);
    const double first = std::ceil(std::max(0., now));
    for (double time = first; time <= end; time += 1.) {
      draw(time);
    }
    return;
  }
  for (auto it = std::ranges::lower_bound(measureGuideTimes_, now);
       it != measureGuideTimes_.end() && *it <= visibleEnd; ++it) {
    draw(*it);
  }
}

void NoteRenderer::draw(render::Canvas &renderer, const NoteVisuals &visuals,
                        std::span<const Note> notes, NoteSide side,
                        const FieldLayout &layout, double now,
                        float perfectWindow, ScrollTiming timing,
                        float barPerMin,
                        std::span<const NoteJudgment> judgments,
                        NoteLayer layer, double playbackRate,
                        bool chainCenterPattern,
                        std::span<const std::uint8_t> highlights) const {
  if (notes.empty()) {
    return;
  }
  const bool center = side == NoteSide::Center;
  const bool hold = layer == NoteLayer::Hold;
  const auto movement = layout.movement(side, timing);
  const auto &prepared =
      lanes_[static_cast<std::size_t>(side)][static_cast<std::size_t>(layer)];
  const double first = now - .5 * perfectWindow - timing.travelBars();
  const double last = now + timing.travelBars();
  for (const auto &block : prepared.blocks) {
    if (block.start > last || block.end < first)
      continue;
    for (const auto [index, tailIndex] :
         std::span(prepared.entries).subspan(block.first, block.count)) {
      const auto &note = notes[index];
      const auto &tail = notes[tailIndex];
      if (note.time > last || tail.time < first)
        continue;
      const auto result = judgments[index].result;
      const bool hit = result && *result != Judgment::Miss;
      const auto start = noteStart(note, side, layout.pianoWidth);
      const auto width = noteWidth(note, side, layout.pianoWidth);
      if (!(width > 0))
        continue;
      const NoteJudgment *holdMiss = nullptr;
      if (hold) {
        const auto &tailState = judgments[tailIndex];
        if (result == Judgment::Miss) {
          holdMiss = &judgments[index];
        } else if (tailState.result == Judgment::Miss) {
          holdMiss = &tailState;
        }
        if (hit && tailState.result && *tailState.result != Judgment::Miss) {
          continue;
        }
      } else if (hit && now >= tail.time) {
        continue;
      }
      const auto seconds = [&](double bars) {
        return std::max(0., bars * 60 / barPerMin / playbackRate);
      };
      render::Color color{1, 1, 1, 1};
      if (holdMiss) {
        const double age = seconds(now - holdMiss->time);
        if (age >= std::min(visuals.holdMiss.duration(), maxHoldMissSeconds))
          continue;
        color = sampleTint(visuals.holdMiss, age);
      } else if (!hold && now - .5 * perfectWindow > note.time) {
        color = sampleTint(visuals.exit, timing.departure(now - note.time));
      } else if (!hold || !hit) {
        const auto &approach = center ? visuals.piano
                               : hold ? visuals.sideHold
                               : note.type == NoteType::Chain
                                   ? visuals.sideChain
                                   : visuals.sideTap;
        color = sampleTint(approach, timing.approach(note.time - now));
      }
      const auto front =
          movement.at(note.time, hit && hold ? note.time : now, perfectWindow);
      const Point origin =
          center ? Point{start, front.y} : Point{front.x, start};
      const NoteCanvas canvas{renderer, origin, side, width};
      const bool highlighted =
          !highlights.empty() && highlights[index] && !result;
      const auto drawStrip = [&](const NoteStrip &strip, float top,
                                 const render::TextureView *emblem = nullptr) {
        const float left = strip.left.w;
        const float right = width - strip.right.w;
        const float bottom = top + strip.body.h;
        canvas.draw(strip.left, 0, left, top, bottom, color);
        const float gap = emblem ? (width - emblem->w) / 2 : 0;
        if (emblem) {
          canvas.draw(strip.body, left, gap, top, bottom, color);
          canvas.draw(strip.body, gap + emblem->w, right, top, bottom, color);
        } else {
          canvas.draw(strip.body, left, right, top, bottom, color);
        }
        canvas.draw(strip.right, right, width, top, bottom, color);
        if (emblem)
          canvas.draw(*emblem, gap, gap + emblem->w, -emblem->h * .5f,
                      emblem->h * .5f, color);
      };
      if (!hold) {
        const bool chain = note.type == NoteType::Chain;
        const auto &strip = chain         ? visuals.chain
                            : highlighted ? visuals.tapChord
                                          : visuals.tap;
        drawStrip(strip, -strip.body.h * .5f,
                  chain && chainCenterPattern ? &visuals.chainEmblem : nullptr);
        continue;
      }

      const auto &head = highlighted ? visuals.holdChordHead : visuals.holdHead;
      const float railStart = head.body.h / 2.f;
      const float tailAnchor =
          visuals.holdTail.body.h * visuals.style.tailPivot;
      const float tailInset = visuals.holdTail.body.h - tailAnchor;
      const auto back = movement.at(tail.time, now, perfectWindow);
      const bool holding = hit;
      const float length = center                   ? front.y - back.y
                           : side == NoteSide::Left ? back.x - front.x
                                                    : front.x - back.x;
      const float distance =
          std::max(holding ? 0.f : std::ceil(railStart + tailInset), length);
      const float tailBottom = tailInset - distance;
      const float leftInset = visuals.holdRails[0].w / 2.f;
      const float rightInset = visuals.holdRails[1].w / 2.f;
      auto pattern = color;
      if (holding) {
        // A broken Hold retains the pattern at the instant it broke.
        const double until = holdMiss ? holdMiss->time : now;
        const auto tint =
            sampleTint(visuals.holding, seconds(until - judgments[index].time));
        pattern.r *= tint.r;
        pattern.g *= tint.g;
        pattern.b *= tint.b;
        pattern.a *= tint.a;
      }
      pattern.a *= visuals.style.patternOpacity;
      canvas.draw(visuals.holdPattern, leftInset, width - rightInset, -distance,
                  0, pattern, distance / visuals.style.patternLength);
      const float fillHeight =
          highlighted ? std::min(distance, visuals.style.chordLength) : 0;
      if (fillHeight > 0) {
        const float left = visuals.holdChordRails[0].w / 2.f;
        const float right = visuals.holdChordRails[1].w / 2.f;
        canvas.draw(visuals.holdChordFill, left, width - right, -fillHeight, 0,
                    color);
      }
      const float railEnd = std::max(railStart, -tailBottom);
      const float accentEnd = std::clamp(fillHeight, railStart, railEnd);
      for (std::size_t i = 0; i < visuals.holdRails.size(); ++i) {
        const auto drawRail = [&](const render::TextureView &rail, float from,
                                  float to) {
          canvas.draw(rail, i == 0 ? 0 : width - rail.w,
                      i == 0 ? rail.w : width, -to, -from, color);
        };
        if (accentEnd > railStart)
          drawRail(visuals.holdChordRails[i], railStart, accentEnd);
        drawRail(visuals.holdRails[i], accentEnd, railEnd);
      }
      drawStrip(visuals.holdTail, -distance - tailAnchor);
      drawStrip(head, -railStart);
    }
  }
}
} // namespace dnx::game
