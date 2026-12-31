#include <algorithm>
#include <cmath>
#include <optional>

#include <dnx/game/playfield_renderer.h>
#include "strip.h"

namespace dnx::game {
namespace {
constexpr double holdMissSeconds = .5;

enum BatchSlotId : std::size_t {
  // Regular layer slots (flushed per highlight group to preserve Z-order).
  TapLeft = 0,
  TapBody,
  TapRight,
  TapChordLeft,
  TapChordBody,
  TapChordRight,
  ChainLeft,
  ChainBody,
  ChainRight,
  ChainEmblem,
  // Hold layer slots (flushed in strict bottom-to-top Z-order).
  HoldPattern = 0,
  HoldingPattern,
  HoldChordFill,
  HoldChordRail0,
  HoldChordRail1,
  HoldRail0,
  HoldRail1,
  HoldTailLeft,
  HoldTailBody,
  HoldTailRight,
  HoldHeadLeft,
  HoldHeadBody,
  HoldHeadRight,
  HoldChordHeadLeft,
  HoldChordHeadBody,
  HoldChordHeadRight,
};

struct NoteCanvas {
  Point origin;
  NoteSide side;
  float span;

  void append(std::vector<render::Vertex> &out, float left, float right,
              float top, float bottom, render::Color tint, float v0 = 0.f,
              float v1 = 1.f) const {
    // Keep the signed endpoints, including a reversed middle on narrow notes.
    const float start = std::clamp(left, 0.f, span);
    const float end = std::clamp(right, 0.f, span);
    if (start == end || bottom <= top) {
      return;
    }
    const float u0 = (start - left) / (right - left);
    const float u1 = (end - left) / (right - left);
    appendStripPart(out, side, origin, {start, top}, {end, bottom}, tint,
                    {u0, v0, u1 - u0, v1 - v0});
  }
};
} // namespace
// Keep chart order even for imported charts with non-monotonic note times.
// Each block covers its longest Hold so seeking past a head cannot hide its
// tail.
void NoteRenderer::prepareLane(NoteSide side, std::span<const Note> notes,
                               std::span<const std::uint8_t> highlights) {
  auto &lane = lanes_[static_cast<std::size_t>(side)];

  for (auto &layer : lane) {
    layer.entries.clear();
    layer.blocks.clear();
  }

  for (std::size_t i = 0; i < notes.size(); ++i) {
    const auto &note = notes[i];
    if (note.type == NoteType::Sub || note.type == NoteType::Bar) {
      continue;
    }
    const bool hold = note.type == NoteType::Hold;
    auto &layer = lane[static_cast<std::size_t>(hold ? NoteLayer::Hold
                                                     : NoteLayer::Regular)];
    std::size_t tail = i;
    if (hold) {
      const auto it = findNoteById(notes, note.subId);
      if (it == notes.end()) {
        continue;
      }
      tail = static_cast<std::size_t>(it - notes.begin());
    }
    layer.entries.push_back({i, tail});
  }

  constexpr std::size_t blockSize = 64;
  for (auto &layer : lane) {
    if (!highlights.empty()) {
      std::ranges::stable_partition(layer.entries, [&](const Entry &entry) {
        return !highlights[entry.head];
      });
    }
    for (std::size_t first = 0; first < layer.entries.size();
         first += blockSize) {
      const auto count = std::min(blockSize, layer.entries.size() - first);
      float start = notes[layer.entries[first].head].time;
      float end = notes[layer.entries[first].tail].time;
      for (std::size_t k = 1; k < count; ++k) {
        start = std::min(start, notes[layer.entries[first + k].head].time);
        end = std::max(end, notes[layer.entries[first + k].tail].time);
      }
      layer.blocks.push_back({first, count, start, end});
    }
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

void NoteRenderer::drawMeasureGuides(render::Canvas &renderer, LineEdges edges,
                                     const Chart &chart, double now,
                                     ScrollTiming timing,
                                     double lastNote) const {
  if (!(timing.rate > 0) || !std::isfinite(timing.rate) ||
      !std::isfinite(now)) {
    return;
  }
  const auto piano = field::movement(NoteSide::Center, timing);
  const auto side = field::movement(NoteSide::Right, timing);
  const double visibleEnd = now + timing.travelBars();
  const bool showLeft = chart.laneEverActive(NoteSide::Left);
  const bool showRight = chart.laneEverActive(NoteSide::Right);
  const float pianoLeft =
      showLeft ? std::max(0.f, std::ceil(canvas::mirrorX(edges.sideInnerX)))
               : 0.f;
  const float pianoRight =
      showRight ? std::min(float(canvas::width), std::floor(edges.sideInnerX))
                : canvas::width;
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
      renderer.fillRect({canvas::mirrorX(sideX) - thickness / 2, 0, thickness,
                         edges.pianoTop},
                        color);
    }
    if (showRight) {
      renderer.fillRect({sideX - thickness / 2, 0, thickness, edges.pianoTop},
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

void NoteRenderer::beginLayer() const {
  for (auto &slot : batches_) {
    slot.vertices.clear();
  }
}

void NoteRenderer::append(const NoteVisuals &visuals,
                          std::span<const Note> notes, NoteSide side,
                          double now, float perfectWindow, ScrollTiming timing,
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
  const auto movement = field::movement(side, timing);
  const auto &prepared =
      lanes_[static_cast<std::size_t>(side)][static_cast<std::size_t>(layer)];
  const double first = now - .5 * perfectWindow - timing.travelBars();
  const double last = now + timing.travelBars();

  if (hold) {
    holdScratch_.patterns.clear();
    holdScratch_.chordFills.clear();
    holdScratch_.leftRails.clear();
    holdScratch_.rightRails.clear();
  }

  const auto pushHoldRect = [&](std::vector<HoldRect> &dest, Point origin,
                                float span, float left, float right, float top,
                                float bottom, render::Color tint,
                                std::uint8_t slot, std::uint8_t priority,
                                float repeats = 1.f) {
    const float start = std::clamp(left, 0.f, span);
    const float end = std::clamp(right, 0.f, span);
    if (start == end || bottom <= top) {
      return;
    }
    const float lu0 = (start - left) / (right - left);
    const float lu1 = (end - left) / (right - left);
    float a0, a1, b0, b1, u0, u1, v0, v1;
    float maxA, maxB;
    if (center) {
      a0 = origin.x + start;
      a1 = origin.x + end;
      b0 = origin.y + top;
      b1 = origin.y + bottom;
      u0 = lu0;
      u1 = lu1;
      v0 = 0.f;
      v1 = repeats;
      maxA = canvas::width;
      maxB = canvas::height;
    } else if (side == NoteSide::Right) {
      a0 = origin.y - end;
      a1 = origin.y - start;
      b0 = origin.x + top;
      b1 = origin.x + bottom;
      u0 = lu1;
      u1 = lu0;
      v0 = 0.f;
      v1 = repeats;
      maxA = canvas::height;
      maxB = canvas::width;
    } else {
      a0 = origin.y - end;
      a1 = origin.y - start;
      b0 = origin.x - bottom;
      b1 = origin.x - top;
      u0 = lu1;
      u1 = lu0;
      v0 = repeats;
      v1 = 0.f;
      maxA = canvas::height;
      maxB = canvas::width;
    }
    if (a0 > a1) {
      std::swap(a0, a1);
      std::swap(u0, u1);
    }
    const float ca0 = std::clamp(a0, 0.f, maxA);
    const float ca1 = std::clamp(a1, 0.f, maxA);
    const float cb0 = std::clamp(b0, 0.f, maxB);
    const float cb1 = std::clamp(b1, 0.f, maxB);
    if (ca1 <= ca0 || cb1 <= cb0) {
      return;
    }
    const float invA = 1.f / (a1 - a0);
    const float invB = 1.f / (b1 - b0);
    dest.push_back({ca0, ca1, cb0, cb1, std::lerp(u0, u1, (ca0 - a0) * invA),
                    std::lerp(u0, u1, (ca1 - a0) * invA),
                    std::lerp(v0, v1, (cb0 - b0) * invB),
                    std::lerp(v0, v1, (cb1 - b0) * invB), tint, slot,
                    priority});
  };

  for (const auto &block : prepared.blocks) {
    if (block.start > last || block.end < first) {
      continue;
    }

    for (const auto [index, tailIndex] :
         std::span(prepared.entries).subspan(block.first, block.count)) {
      const auto &note = notes[index];
      const auto &tail = notes[tailIndex];
      if (note.time > last || tail.time < first) {
        continue;
      }
      const auto result = judgments[index].result;
      const bool hit = result && *result != Judgment::Miss;
      const auto start = noteStart(note, side);
      const auto width = noteWidth(note, side);
      if (!(width > 0)) {
        continue;
      }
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
      render::Color color{1, 1, 1, 1};
      if (holdMiss) {
        const double age = std::max(0., (now - holdMiss->time) * 60 /
                                            barPerMin / playbackRate);
        if (age >= holdMissSeconds) {
          continue;
        }
        color.a = static_cast<float>(1 - age / holdMissSeconds);
      } else if (!hold && now - .5 * perfectWindow > note.time) {
        color.a = 1 - timing.departure(now - note.time);
      } else if (!center && (!hold || !hit)) {
        const float progress =
            std::clamp(timing.approach(note.time - now), 0.f, 1.f);
        const float fade = std::sqrt(progress);
        color.a =
            note.type == NoteType::Chain ? fade : std::lerp(.2f, 1.f, fade);
      }
      const auto front =
          movement.at(note.time, hit && hold ? note.time : now, perfectWindow);
      const Point origin =
          center ? Point{start, front.y} : Point{front.x, start};
      const NoteCanvas canvas{origin, side, width};
      const bool highlighted =
          !highlights.empty() && highlights[index] && !result;
      const auto appendStrip =
          [&](const NoteStrip &strip, std::size_t leftSlot,
              std::size_t bodySlot, std::size_t rightSlot, float top,
              const render::TextureView *emblem = nullptr,
              std::size_t emblemSlot = 0, float clipTop = -1e9f,
              float clipBottom = 1e9f) {
            const float left = strip.left.w;
            const float right = width - strip.right.w;
            const float bottom = top + strip.body.h;
            const float cTop = std::max(top, clipTop);
            const float cBot = std::min(bottom, clipBottom);
            if (cBot <= cTop || !(strip.body.h > 0)) {
              return;
            }
            const float invH = 1.f / strip.body.h;
            const float v0 = (cTop - top) * invH;
            const float v1 = (cBot - top) * invH;
            canvas.append(batches_[leftSlot].vertices, 0, left, cTop, cBot,
                          color, v0, v1);
            const float gap = emblem ? (width - emblem->w) / 2 : 0;
            if (emblem) {
              canvas.append(batches_[bodySlot].vertices, left, gap, cTop, cBot,
                            color, v0, v1);
              canvas.append(batches_[bodySlot].vertices, gap + emblem->w, right,
                            cTop, cBot, color, v0, v1);
            } else {
              canvas.append(batches_[bodySlot].vertices, left, right, cTop,
                            cBot, color, v0, v1);
            }
            canvas.append(batches_[rightSlot].vertices, right, width, cTop,
                          cBot, color, v0, v1);
            if (emblem) {
              canvas.append(batches_[emblemSlot].vertices, gap, gap + emblem->w,
                            -emblem->h * .5f, emblem->h * .5f, color);
            }
          };
      if (!hold) {
        const bool chain = note.type == NoteType::Chain;
        if (chain) {
          appendStrip(visuals.chain, ChainLeft, ChainBody, ChainRight,
                      -visuals.chain.body.h * .5f,
                      chainCenterPattern ? &visuals.chainEmblem : nullptr,
                      ChainEmblem);
        } else if (highlighted) {
          appendStrip(visuals.tapChord, TapChordLeft, TapChordBody,
                      TapChordRight, -visuals.tapChord.body.h * .5f);
        } else {
          appendStrip(visuals.tap, TapLeft, TapBody, TapRight,
                      -visuals.tap.body.h * .5f);
        }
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
      const float railEnd = std::max(railStart, -tailBottom);
      const float headFillInset =
          std::clamp(visuals.holdHeadFillInset, 0.f, railStart);
      const float tailFillInset =
          std::clamp(visuals.holdTailFillInset, 0.f, tailInset);
      const float patternTop = tailBottom - tailFillInset;
      const float patternBottom = -railStart + headFillInset;
      const float patternHeight = patternBottom - patternTop;
      if (patternHeight > 0) {
        auto fill = color;
        fill.a *= visuals.style.patternOpacity;
        pushHoldRect(holdScratch_.patterns, origin, width, leftInset,
                     width - rightInset, patternTop, patternBottom, fill,
                     holding ? HoldingPattern : HoldPattern, holding ? 1 : 0,
                     patternHeight / visuals.style.patternLength);
      }
      const float fillHeight =
          highlighted ? std::min(distance, visuals.style.chordLength) : 0;
      const float accentEnd = std::clamp(fillHeight, railStart, railEnd);
      if (accentEnd > railStart) {
        const float left = visuals.holdChordRails[0].w / 2.f;
        const float right = visuals.holdChordRails[1].w / 2.f;
        pushHoldRect(holdScratch_.chordFills, origin, width, left,
                     width - right, -accentEnd, -railStart, color,
                     HoldChordFill, 0);
      }
      for (std::size_t i = 0; i < visuals.holdRails.size(); ++i) {
        auto &railDest =
            i == 0 ? holdScratch_.leftRails : holdScratch_.rightRails;
        const auto pushRail = [&](std::uint8_t slot, std::uint8_t priority,
                                  const render::TextureView &rail, float from,
                                  float to) {
          pushHoldRect(railDest, origin, width, i == 0 ? 0 : width - rail.w,
                       i == 0 ? rail.w : width, -to, -from, color, slot,
                       priority);
        };
        if (accentEnd > railStart) {
          pushRail(i == 0 ? HoldChordRail0 : HoldChordRail1, 1,
                   visuals.holdChordRails[i], railStart, accentEnd);
        }
        pushRail(i == 0 ? HoldRail0 : HoldRail1, 0, visuals.holdRails[i],
                 accentEnd, railEnd);
      }
      const float visTop =
          center ? -origin.y
                 : (side == NoteSide::Right ? -origin.x
                                            : origin.x - canvas::width);
      const float visBottom =
          center
              ? canvas::height - origin.y
              : (side == NoteSide::Right ? canvas::width - origin.x : origin.x);
      const float tailTop = -distance - tailAnchor;
      float tailClipBottom = visBottom;
      float headClipTop = visTop;
      if (tailBottom > -railStart) {
        const float seam = std::clamp((patternTop + patternBottom) * .5f,
                                      -railStart, patternBottom);
        tailClipBottom = std::min(tailClipBottom, seam);
        headClipTop = std::max(headClipTop, seam);
      }
      if (tailTop + visuals.holdTail.body.h > visTop &&
          tailTop < tailClipBottom) {
        appendStrip(visuals.holdTail, HoldTailLeft, HoldTailBody, HoldTailRight,
                    tailTop, nullptr, 0, visTop, tailClipBottom);
      }
      if (-railStart + head.body.h > headClipTop && -railStart < visBottom) {
        if (highlighted) {
          appendStrip(visuals.holdChordHead, HoldChordHeadLeft,
                      HoldChordHeadBody, HoldChordHeadRight, -railStart,
                      nullptr, 0, headClipTop, visBottom);
        } else {
          appendStrip(visuals.holdHead, HoldHeadLeft, HoldHeadBody,
                      HoldHeadRight, -railStart, nullptr, 0, headClipTop,
                      visBottom);
        }
      }
    }
  }

  if (hold) {
    const auto emitRect = [&](const HoldRect &r, float sa0, float sa1,
                              float sb0, float sb1) {
      const float invA = 1.f / (r.a1 - r.a0);
      const float invB = 1.f / (r.b1 - r.b0);
      const float u0 = std::lerp(r.u0, r.u1, (sa0 - r.a0) * invA);
      const float u1 = std::lerp(r.u0, r.u1, (sa1 - r.a0) * invA);
      const float v0 = std::lerp(r.v0, r.v1, (sb0 - r.b0) * invB);
      const float v1 = std::lerp(r.v0, r.v1, (sb1 - r.b0) * invB);
      auto &out = batches_[r.slot].vertices;
      const std::size_t base = out.size();
      if (center) {
        out.push_back({{sa0, sb0}, r.color, {u0, v0}});
        out.push_back({{sa1, sb0}, r.color, {u1, v0}});
        out.push_back({{sa1, sb1}, r.color, {u1, v1}});
        out.push_back({{sa0, sb1}, r.color, {u0, v1}});
      } else {
        out.push_back({{sb0, sa0}, r.color, {u0, v0}});
        out.push_back({{sb1, sa0}, r.color, {u0, v1}});
        out.push_back({{sb1, sa1}, r.color, {u1, v1}});
        out.push_back({{sb0, sa1}, r.color, {u1, v0}});
      }
      return base;
    };

    const auto emitCapped = [&](const std::vector<HoldRect> &rects,
                                std::size_t maxOverlap) {
      if (rects.size() <= maxOverlap) {
        for (const auto &r : rects) {
          emitRect(r, r.a0, r.a1, r.b0, r.b1);
        }
        return;
      }
      constexpr float eps = 1e-3f;
      auto &aCoords = holdScratch_.aCoords;
      auto &bCoords = holdScratch_.bCoords;
      auto &stripIndices = holdScratch_.stripIndices;
      auto &cellIndices = holdScratch_.cellIndices;
      aCoords.clear();
      aCoords.reserve(rects.size() * 2);
      for (const auto &r : rects) {
        aCoords.push_back(r.a0);
        aCoords.push_back(r.a1);
      }
      std::ranges::sort(aCoords);
      aCoords.erase(
          std::unique(aCoords.begin(), aCoords.end(),
                      [](float x, float y) { return std::abs(x - y) <= eps; }),
          aCoords.end());

      struct ActiveRun {
        std::size_t rectIdx = 0;
        std::size_t vertBase = 0;
        float endB = 0;
      };

      for (std::size_t ai = 0; ai + 1 < aCoords.size(); ++ai) {
        const float sa0 = aCoords[ai];
        const float sa1 = aCoords[ai + 1];
        if (sa1 - sa0 <= eps) {
          continue;
        }
        const float midA = (sa0 + sa1) * .5f;
        stripIndices.clear();
        for (std::size_t i = 0; i < rects.size(); ++i) {
          if (rects[i].a0 <= midA && midA <= rects[i].a1) {
            stripIndices.push_back(i);
          }
        }
        if (stripIndices.empty()) {
          continue;
        }
        if (stripIndices.size() <= maxOverlap) {
          for (const std::size_t i : stripIndices) {
            emitRect(rects[i], sa0, sa1, rects[i].b0, rects[i].b1);
          }
          continue;
        }

        bCoords.clear();
        bCoords.reserve(stripIndices.size() * 2);
        for (const std::size_t i : stripIndices) {
          bCoords.push_back(rects[i].b0);
          bCoords.push_back(rects[i].b1);
        }
        std::ranges::sort(bCoords);
        bCoords.erase(std::unique(bCoords.begin(), bCoords.end(),
                                  [](float x, float y) {
                                    return std::abs(x - y) <= eps;
                                  }),
                      bCoords.end());

        std::array<ActiveRun, 2> prevRuns{};
        std::size_t prevCount = 0;

        for (std::size_t bi = 0; bi + 1 < bCoords.size(); ++bi) {
          const float sb0 = bCoords[bi];
          const float sb1 = bCoords[bi + 1];
          if (sb1 - sb0 <= eps) {
            continue;
          }
          const float midB = (sb0 + sb1) * .5f;
          cellIndices.clear();
          for (const std::size_t i : stripIndices) {
            if (rects[i].b0 <= midB && midB <= rects[i].b1) {
              cellIndices.push_back(i);
            }
          }
          if (cellIndices.empty()) {
            prevCount = 0;
            continue;
          }
          if (cellIndices.size() > maxOverlap) {
            std::partial_sort(
                cellIndices.begin(),
                cellIndices.begin() + static_cast<std::ptrdiff_t>(maxOverlap),
                cellIndices.end(), [&](std::size_t lhs, std::size_t rhs) {
                  const auto &a = rects[lhs];
                  const auto &b = rects[rhs];
                  if (a.priority != b.priority) {
                    return a.priority > b.priority;
                  }
                  if (a.color.a != b.color.a) {
                    return a.color.a > b.color.a;
                  }
                  return lhs > rhs;
                });
            cellIndices.resize(maxOverlap);
            std::ranges::sort(cellIndices);
          }

          std::array<ActiveRun, 2> nextRuns{};
          std::size_t nextCount = 0;
          for (const std::size_t idx : cellIndices) {
            const auto &r = rects[idx];
            bool extended = false;
            for (std::size_t p = 0; p < prevCount; ++p) {
              if (prevRuns[p].rectIdx == idx &&
                  std::abs(prevRuns[p].endB - sb0) <= eps) {
                auto &out = batches_[r.slot].vertices;
                const std::size_t base = prevRuns[p].vertBase;
                const float v1 =
                    std::lerp(r.v0, r.v1, (sb1 - r.b0) / (r.b1 - r.b0));
                if (center) {
                  out[base + 2].position.y = sb1;
                  out[base + 2].uv.y = v1;
                  out[base + 3].position.y = sb1;
                  out[base + 3].uv.y = v1;
                } else {
                  out[base + 1].position.x = sb1;
                  out[base + 1].uv.y = v1;
                  out[base + 2].position.x = sb1;
                  out[base + 2].uv.y = v1;
                }
                nextRuns[nextCount++] = {idx, base, sb1};
                extended = true;
                break;
              }
            }
            if (!extended) {
              const std::size_t base = emitRect(r, sa0, sa1, sb0, sb1);
              nextRuns[nextCount++] = {idx, base, sb1};
            }
          }
          prevRuns = nextRuns;
          prevCount = nextCount;
        }
      }
    };

    emitCapped(holdScratch_.patterns, 2);
    emitCapped(holdScratch_.chordFills, 1);
    emitCapped(holdScratch_.leftRails, 2);
    emitCapped(holdScratch_.rightRails, 2);
  }
}

void NoteRenderer::flushLayer(render::Canvas &renderer,
                              const NoteVisuals &visuals,
                              NoteLayer layer) const {
  const auto flushSlot =
      [&](std::size_t slot, const render::TextureView &texture,
          render::AddressMode address = render::AddressMode::Clamp) {
        auto &verts = batches_[slot].vertices;
        if (!verts.empty()) {
          renderer.quads(texture, verts, render::BlendMode::Alpha, address);
          verts.clear();
        }
      };

  if (layer == NoteLayer::Regular) {
    flushSlot(TapLeft, visuals.tap.left);
    flushSlot(TapBody, visuals.tap.body);
    flushSlot(TapRight, visuals.tap.right);
    flushSlot(ChainLeft, visuals.chain.left);
    flushSlot(ChainBody, visuals.chain.body);
    flushSlot(ChainRight, visuals.chain.right);
    flushSlot(ChainEmblem, visuals.chainEmblem);
    flushSlot(TapChordLeft, visuals.tapChord.left);
    flushSlot(TapChordBody, visuals.tapChord.body);
    flushSlot(TapChordRight, visuals.tapChord.right);
  } else {
    flushSlot(HoldPattern, visuals.holdPattern, render::AddressMode::Repeat);
    flushSlot(HoldingPattern, visuals.holdingPattern,
              render::AddressMode::Repeat);
    flushSlot(HoldChordFill, visuals.holdChordFill);
    flushSlot(HoldChordRail0, visuals.holdChordRails[0]);
    flushSlot(HoldChordRail1, visuals.holdChordRails[1]);
    flushSlot(HoldRail0, visuals.holdRails[0]);
    flushSlot(HoldRail1, visuals.holdRails[1]);
    flushSlot(HoldTailLeft, visuals.holdTail.left);
    flushSlot(HoldTailBody, visuals.holdTail.body);
    flushSlot(HoldTailRight, visuals.holdTail.right);
    flushSlot(HoldHeadLeft, visuals.holdHead.left);
    flushSlot(HoldHeadBody, visuals.holdHead.body);
    flushSlot(HoldHeadRight, visuals.holdHead.right);
    flushSlot(HoldChordHeadLeft, visuals.holdChordHead.left);
    flushSlot(HoldChordHeadBody, visuals.holdChordHead.body);
    flushSlot(HoldChordHeadRight, visuals.holdChordHead.right);
  }
}

void NoteRenderer::draw(render::Canvas &renderer, const NoteVisuals &visuals,
                        std::span<const Note> notes, NoteSide side, double now,
                        float perfectWindow, ScrollTiming timing,
                        float barPerMin,
                        std::span<const NoteJudgment> judgments,
                        NoteLayer layer, double playbackRate,
                        bool chainCenterPattern,
                        std::span<const std::uint8_t> highlights) const {
  beginLayer();
  append(visuals, notes, side, now, perfectWindow, timing, barPerMin, judgments,
         layer, playbackRate, chainCenterPattern, highlights);
  flushLayer(renderer, visuals, layer);
}
} // namespace dnx::game
