#include "dnx/note_renderer.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace dnx {
namespace {
NoteMovement noteMovement(const Layout &layout, NoteSide side, bool hold,
                          float dropSpeed, bool accel) {
  auto movement = side == NoteSide::Center ? layout.pianoMovement()
                                           : layout.sideMovement(hold);
  // CMP_RegionPad.setNoteList replaces the serialized speeds at runtime.
  movement.enterSpeed = movement.exitSpeed = 2.f * dropSpeed;
  movement.accel = accel;
  return movement;
}

struct NoteCanvas {
  Renderer &renderer;
  Point origin;
  NoteSide side;
  float span;

  void draw(const Texture &texture, float left, float right, float bottom,
            float top, SDL_FColor tint, float repeats = 1) const {
    // Keep the signed endpoints, including a reversed middle on narrow notes.
    const float start = std::clamp(left, 0.f, span);
    const float end = std::clamp(right, 0.f, span);
    if (start == end || top <= bottom)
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
                                     double now, float dropSpeed, bool accel,
                                     double lastNote) const {
  if (!(dropSpeed > 0) || !std::isfinite(dropSpeed) || !std::isfinite(now)) {
    return;
  }
  const auto piano =
      noteMovement(layout, NoteSide::Center, false, dropSpeed, accel);
  const auto side =
      noteMovement(layout, NoteSide::Right, false, dropSpeed, accel);
  const double visibleEnd = now + 1.0 / piano.enterSpeed;
  const float scale = renderer.logicalH() / 1080.f;
  const float width = renderer.logicalW();
  const float centerX = width / 2;
  const bool showLeft = chart.leftRegion != RegionType::None;
  const bool showRight = chart.rightRegion != RegionType::None;
  const float sideInnerX = edges.sideInnerX * scale;
  const float pianoLeft =
      showLeft ? std::max(0.f, std::ceil(centerX - sideInnerX)) : 0.f;
  const float pianoRight =
      showRight ? std::min(width, std::floor(centerX + sideInnerX)) : width;
  const auto screenY = [scale](float y) { return (540.f - y) * scale; };
  const float sideTop =
      screenY(layout.sideLine.center.y + layout.sideLine.size.y / 2);
  const float sideHeight = screenY(edges.pianoTop) - sideTop;
  constexpr float thickness = 3.f, maxAlpha = 128.f;
  const auto draw = [&](double time) {
    const float y = piano.at(time, now, 0).y;
    const float approach = (piano.start.y - y) / (piano.start.y - piano.end.y);
    const auto opacity =
        std::clamp(std::min(approach * 6.f, (1.f - approach) * 12.f), 0.f, 1.f);
    const auto color =
        Color::white().withAlpha(static_cast<Uint8>(opacity * maxAlpha));
    renderer.fillRect(pianoLeft, screenY(y) - thickness / 2,
                      pianoRight - pianoLeft, thickness, color);
    const float sideOffset = side.at(time, now, 0).x * scale;
    if (showLeft) {
      renderer.fillRect(centerX - sideOffset - thickness / 2, sideTop,
                        thickness, sideHeight, color);
    }
    if (showRight) {
      renderer.fillRect(centerX + sideOffset - thickness / 2, sideTop,
                        thickness, sideHeight, color);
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
                        float perfectWindow, float dropSpeed, float barPerMin,
                        std::span<const NoteJudgment> judgments,
                        NoteLayer layer, double playbackRate, bool accel,
                        bool chainCenterPattern,
                        std::span<const std::uint8_t> highlights) const {
  if (notes.empty()) {
    return;
  }
  const bool center = side == NoteSide::Center;
  const bool hold = layer == NoteLayer::Hold;
  const auto movement = noteMovement(layout, side, hold, dropSpeed, accel);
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
    if (note.time > now + 1.0 / movement.enterSpeed) {
      continue;
    }
    const auto start = noteStart(note, side, layout.pianoWidth());
    const auto width = noteWidth(note, side, layout.pianoWidth());
    if (!(width > 0))
      continue;
    const auto tail = hold ? findNoteById(notes, note.subId) : notes.end();
    const double endTime = hold ? tail->time : note.time;
    if (endTime < now - .5 * perfectWindow - 1.0 / movement.exitSpeed) {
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
    float opacity = 1.f;
    if (holdMiss) {
      const double seconds =
          (now - holdMiss->time) * 60 / barPerMin / playbackRate;
      if (seconds >= .5) {
        continue;
      }
      opacity = 1 - std::clamp(static_cast<float>(seconds * 2), 0.f, 1.f);
    }
    auto front =
        movement.at(note.time, hit && hold ? note.time : now, perfectWindow);
    if (center || hold) {
      front.x = start;
    } else {
      front.y = start;
    }
    // Local 90-degree hold rotation has the same world axes as the normal side
    // note.
    Point origin = hold && !center ? Point{-front.y, front.x} : front;
    if (!center && hold && !holdMiss && !hit) {
      const float enterT =
          static_cast<float>(1 - (note.time - now) * movement.enterSpeed);
      opacity = .8f * std::sqrt(std::max(0.f, enterT)) + .2f;
    } else if (!hold) {
      const float enterT =
          static_cast<float>(1 - (note.time - now) * movement.enterSpeed);
      if (now - .5 * perfectWindow > note.time) {
        opacity = 1 - std::clamp(static_cast<float>((now - note.time) *
                                                    movement.exitSpeed),
                                 0.f, 1.f);
      } else if (!center) {
        opacity = note.type == NoteType::Chain
                      ? std::sqrt(std::max(0.f, enterT))
                      : .8f * std::sqrt(std::max(0.f, enterT)) + .2f;
      }
    }
    const NoteCanvas canvas{renderer, origin, side, width};
    const SDL_FColor color{1, 1, 1, opacity};
    const bool highlighted =
        !highlights.empty() && highlights[index] && !result;
    const auto drawStrip = [&](const NoteStrip &strip, float bottom,
                               const Texture *emblem = nullptr) {
      const float left = strip.left.w;
      const float right = width - strip.right.w;
      const float top = bottom + strip.body.h;
      canvas.draw(strip.left, 0, left, bottom, top, color);
      const float gap = emblem ? (width - emblem->w) / 2 : 0;
      if (emblem) {
        canvas.draw(strip.body, left, gap, bottom, top, color);
        canvas.draw(strip.body, gap + emblem->w, right, bottom, top, color);
      } else {
        canvas.draw(strip.body, left, right, bottom, top, color);
      }
      canvas.draw(strip.right, right, width, bottom, top, color);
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
    const float tailInset = holdTail_.body.h * style_.tailPivot;
    const auto back = movement.at(tail->time, now, perfectWindow);
    const bool holding = hit;
    const float distance = std::max(
        holding ? 0.f : std::ceil(railStart + tailInset), back.y - front.y);
    const float tailBottom = distance - tailInset;
    const float leftInset = holdRails_[0].w / 2.f;
    const float rightInset = holdRails_[1].w / 2.f;
    const auto tint = holding ? style_.holdingTint : std::array{1.f, 1.f, 1.f};
    SDL_SetRenderTextureAddressMode(renderer.handle(), SDL_TEXTURE_ADDRESS_WRAP,
                                    SDL_TEXTURE_ADDRESS_WRAP);
    canvas.draw(holdPattern_, leftInset, width - rightInset, 0, distance,
                {tint[0], tint[1], tint[2], opacity * style_.patternOpacity},
                distance / style_.patternLength);
    SDL_SetRenderTextureAddressMode(renderer.handle(),
                                    SDL_TEXTURE_ADDRESS_CLAMP,
                                    SDL_TEXTURE_ADDRESS_CLAMP);
    const float fillHeight =
        highlighted ? std::min(distance, style_.chordLength) : 0;
    if (fillHeight > 0) {
      const float left = holdChordRails_[0].w / 2.f;
      const float right = holdChordRails_[1].w / 2.f;
      canvas.draw(holdChordFill_, left, width - right, 0, fillHeight, color);
    }
    const float railEnd = std::max(railStart, tailBottom);
    const float accentEnd = std::clamp(fillHeight, railStart, railEnd);
    for (std::size_t i = 0; i < holdRails_.size(); ++i) {
      const auto drawRail = [&](const Texture &rail, float from, float to) {
        canvas.draw(rail, i == 0 ? 0 : width - rail.w, i == 0 ? rail.w : width,
                    from, to, color);
      };
      if (accentEnd > railStart)
        drawRail(holdChordRails_[i], railStart, accentEnd);
      drawRail(holdRails_[i], accentEnd, railEnd);
    }
    drawStrip(holdTail_, tailBottom);
    drawStrip(head, -railStart);
  }
}
} // namespace dnx
