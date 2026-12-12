#include "dnx/note_renderer.h"
#include "dnx/json.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace dnx {
namespace {
constexpr double maxHoldMissSeconds = 1;
enum class NoteTiming { Progress, Seconds, LoopableSeconds };

AnimationClip loadNoteClip(const GameplayTheme &theme, std::string_view key,
                           NoteTiming timing = NoteTiming::Progress) {
  return theme.load(key, [&](const ResourceId &file) {
    const auto data = readAnimationJson(file);
    for (const auto &[name, value] : data.items()) {
      if (name != "duration" && name != "loop" && name != "tracks")
        throw std::invalid_argument("unsupported note animation field: " +
                                    name);
    }
    auto clip = AnimationClip::read(data);
    if ((timing == NoteTiming::Progress && clip.duration() != 1) ||
        (timing != NoteTiming::LoopableSeconds && clip.loops()))
      throw std::invalid_argument("invalid note animation timing");
    for (const auto &[name, track] : clip.tracks()) {
      if (name == "opacity")
        track.validateValues(0, 1);
      else if (name == "color.r" || name == "color.g" || name == "color.b")
        track.validateValues(0, 16);
      else
        throw std::invalid_argument("unsupported note animation track: " +
                                    name);
    }
    return clip;
  });
}

SDL_FColor sampleTint(const AnimationClip &clip, double elapsed) {
  const double time = clip.localTime(elapsed);
  SDL_FColor tint{1, 1, 1, 1};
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
  Renderer &renderer;
  Point origin;
  NoteSide side;
  float span;

  void draw(const Texture &texture, float left, float right, float top,
            float bottom, SDL_FColor tint, float repeats = 1) const {
    // Keep the signed endpoints, including a reversed middle on narrow notes.
    const float start = std::clamp(left, 0.f, span);
    const float end = std::clamp(right, 0.f, span);
    if (start == end || bottom <= top)
      return;
    const float u0 = (start - left) / (right - left);
    const float u1 = (end - left) / (right - left);
    renderer.drawStripPart(texture, side, origin, {start, top}, {end, bottom},
                           tint, {u0, 0, u1 - u0, repeats});
  }
};
} // namespace
void NoteRenderer::load(Renderer &renderer, const GameplayTheme &theme,
                        bool chordCue) {
  style_ = theme.notes;
  const auto strip = [&](std::string_view key) {
    auto [left, body, right] =
        theme.group<3>(renderer, key, {"left", "body", "right"});
    return NoteStrip{std::move(left), std::move(body), std::move(right)};
  };
  if (!holdPattern_.valid()) {
    piano_ = loadNoteClip(theme, "animations.notes.approach.piano");
    sideTap_ = loadNoteClip(theme, "animations.notes.approach.sideTap");
    sideChain_ = loadNoteClip(theme, "animations.notes.approach.sideChain");
    sideHold_ = loadNoteClip(theme, "animations.notes.approach.sideHold");
    exit_ = loadNoteClip(theme, "animations.notes.exit");
    holding_ = loadNoteClip(theme, "animations.notes.holding",
                            NoteTiming::LoopableSeconds);
    holdMiss_ =
        loadNoteClip(theme, "animations.notes.holdMiss", NoteTiming::Seconds);
    holdPattern_ = theme.image(renderer, "notes.hold.pattern");
    tap_ = strip("notes.tap.normal");
    chain_ = strip("notes.chain.normal");
    chainEmblem_ = theme.image(renderer, "notes.chain.emblem");
    holdHead_ = strip("notes.hold.head");
    holdTail_ = strip("notes.hold.tail");
    holdRails_ =
        theme.group<2>(renderer, "notes.hold.rails", {"left", "right"});
  }
  if (chordCue && !holdChordFill_.valid()) {
    tapChord_ = strip("notes.tap.chord");
    holdChordHead_ = strip("notes.hold.headChord");
    holdChordRails_ =
        theme.group<2>(renderer, "notes.hold.railsChord", {"left", "right"});
    holdChordFill_ = theme.image(renderer, "notes.hold.chordFill");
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

void NoteRenderer::drawMeasureGuides(Renderer &renderer, const Layout &layout,
                                     LineEdges edges, const Chart &chart,
                                     double now, ScrollTiming timing,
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
    const auto color =
        Color::white().withAlpha(static_cast<Uint8>(opacity * maxAlpha));
    renderer.fillRect(pianoLeft, y - thickness / 2, pianoRight - pianoLeft,
                      thickness, color);
    const float sideX = side.at(time, now, 0).x;
    if (showLeft) {
      renderer.fillRect(canvas::mirrorX(sideX) - thickness / 2, sideTop,
                        thickness, sideHeight, color);
    }
    if (showRight) {
      renderer.fillRect(sideX - thickness / 2, sideTop, thickness, sideHeight,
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

void NoteRenderer::draw(Renderer &renderer, std::span<const Note> notes,
                        NoteSide side, const Layout &layout, double now,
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
  for (const auto &note : notes) {
    if (note.type == NoteType::Sub || note.type == NoteType::Bar) {
      continue;
    }
    const auto index = static_cast<std::size_t>(&note - notes.data());
    const auto result = judgments[index].result;
    const bool hit = result && *result != Judgment::Miss;
    if ((note.type == NoteType::Hold) != hold) {
      continue;
    }
    if (note.time > now + timing.travelBars()) {
      continue;
    }
    const auto start = noteStart(note, side, layout.pianoWidth());
    const auto width = noteWidth(note, side, layout.pianoWidth());
    if (!(width > 0))
      continue;
    const auto tail = hold ? findNoteById(notes, note.subId) : notes.end();
    const double endTime = hold ? tail->time : note.time;
    if (endTime < now - .5 * perfectWindow - timing.travelBars()) {
      continue;
    }
    const NoteJudgment *holdMiss = nullptr;
    if (hold) {
      const auto &tailState = judgments[tail - notes.begin()];
      if (result == Judgment::Miss) {
        holdMiss = &judgments[index];
      } else if (tailState.result == Judgment::Miss) {
        holdMiss = &tailState;
      }
      if (hit && tailState.result && *tailState.result != Judgment::Miss) {
        continue;
      }
    } else if (hit && now >= endTime) {
      continue;
    }
    const auto seconds = [&](double bars) {
      return std::max(0., bars * 60 / barPerMin / playbackRate);
    };
    SDL_FColor color{1, 1, 1, 1};
    if (holdMiss) {
      const double age = seconds(now - holdMiss->time);
      if (age >= std::min(holdMiss_.duration(), maxHoldMissSeconds))
        continue;
      color = sampleTint(holdMiss_, age);
    } else if (!hold && now - .5 * perfectWindow > note.time) {
      color = sampleTint(exit_, timing.departure(now - note.time));
    } else if (!hold || !hit) {
      const auto &approach = center                         ? piano_
                             : hold                         ? sideHold_
                             : note.type == NoteType::Chain ? sideChain_
                                                            : sideTap_;
      color = sampleTint(approach, timing.approach(note.time - now));
    }
    const auto front =
        movement.at(note.time, hit && hold ? note.time : now, perfectWindow);
    const Point origin = center ? Point{start, front.y} : Point{front.x, start};
    const NoteCanvas canvas{renderer, origin, side, width};
    const bool highlighted =
        !highlights.empty() && highlights[index] && !result;
    const auto drawStrip = [&](const NoteStrip &strip, float top,
                               const Texture *emblem = nullptr) {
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
      const auto &strip = chain ? chain_ : highlighted ? tapChord_ : tap_;
      drawStrip(strip, -strip.body.h * .5f,
                chain && chainCenterPattern ? &chainEmblem_ : nullptr);
      continue;
    }

    const auto &head = highlighted ? holdChordHead_ : holdHead_;
    const float railStart = head.body.h / 2.f;
    const float tailAnchor = holdTail_.body.h * style_.tailPivot;
    const float tailInset = holdTail_.body.h - tailAnchor;
    const auto back = movement.at(tail->time, now, perfectWindow);
    const bool holding = hit;
    const float length = center                   ? front.y - back.y
                         : side == NoteSide::Left ? back.x - front.x
                                                  : front.x - back.x;
    const float distance =
        std::max(holding ? 0.f : std::ceil(railStart + tailInset), length);
    const float tailBottom = tailInset - distance;
    const float leftInset = holdRails_[0].w / 2.f;
    const float rightInset = holdRails_[1].w / 2.f;
    auto pattern = color;
    if (holding) {
      // A broken Hold retains the pattern at the instant it broke.
      const double until = holdMiss ? holdMiss->time : now;
      const auto tint =
          sampleTint(holding_, seconds(until - judgments[index].time));
      pattern.r *= tint.r;
      pattern.g *= tint.g;
      pattern.b *= tint.b;
      pattern.a *= tint.a;
    }
    pattern.a *= style_.patternOpacity;
    SDL_SetRenderTextureAddressMode(renderer.handle(), SDL_TEXTURE_ADDRESS_WRAP,
                                    SDL_TEXTURE_ADDRESS_WRAP);
    canvas.draw(holdPattern_, leftInset, width - rightInset, -distance, 0,
                pattern, distance / style_.patternLength);
    SDL_SetRenderTextureAddressMode(renderer.handle(),
                                    SDL_TEXTURE_ADDRESS_CLAMP,
                                    SDL_TEXTURE_ADDRESS_CLAMP);
    const float fillHeight =
        highlighted ? std::min(distance, style_.chordLength) : 0;
    if (fillHeight > 0) {
      const float left = holdChordRails_[0].w / 2.f;
      const float right = holdChordRails_[1].w / 2.f;
      canvas.draw(holdChordFill_, left, width - right, -fillHeight, 0, color);
    }
    const float railEnd = std::max(railStart, -tailBottom);
    const float accentEnd = std::clamp(fillHeight, railStart, railEnd);
    for (std::size_t i = 0; i < holdRails_.size(); ++i) {
      const auto drawRail = [&](const Texture &rail, float from, float to) {
        canvas.draw(rail, i == 0 ? 0 : width - rail.w, i == 0 ? rail.w : width,
                    -to, -from, color);
      };
      if (accentEnd > railStart)
        drawRail(holdChordRails_[i], railStart, accentEnd);
      drawRail(holdRails_[i], accentEnd, railEnd);
    }
    drawStrip(holdTail_, -distance - tailAnchor);
    drawStrip(head, -railStart);
  }
}
} // namespace dnx
