#include "dnx/note_renderer.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <format>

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

// Coordinates here are note-local: X spans the note, Y follows its travel axis.
SDL_FPoint screenNotePoint(Point origin, NoteSide side, float scale, float x,
                           float y) {
  Point p = side == NoteSide::Center ? Point{origin.x + x, origin.y + y}
                                     : Point{origin.x - y, origin.y + x};
  if (side == NoteSide::Left) {
    p.x = -p.x;
  }
  return {(p.x + 960.f) * scale, (540.f - p.y) * scale};
}

void sprite(Renderer &renderer, const Texture &texture, Point origin,
            NoteSide side, float x, float y, float width, float height,
            float pivotY = .5f, SDL_FRect uv = {0, 0, 1, 1},
            SDL_FColor tint = {1, 1, 1, 1}) {
  const float scale = static_cast<float>(renderer.logicalH()) / 1080.f;
  auto screen = [&](float dx, float dy) {
    return screenNotePoint(origin, side, scale, dx, dy);
  };
  const float top = y + height * (1.f - pivotY);
  const float bottom = y - height * pivotY;

  const std::array<SDL_Vertex, 4> vertices{
      {{screen(x, top), tint, {uv.x, uv.y}},
       {screen(x + width, top), tint, {uv.x + uv.w, uv.y}},
       {screen(x + width, bottom), tint, {uv.x + uv.w, uv.y + uv.h}},
       {screen(x, bottom), tint, {uv.x, uv.y + uv.h}}}};
  constexpr std::array indices{0, 1, 2, 0, 2, 3};
  SDL_RenderGeometry(renderer.handle(), texture.tex, vertices.data(),
                     vertices.size(), indices.data(), indices.size());
}
} // namespace
void NoteRenderer::load(Renderer &renderer, bool chordCue) {
  const auto root = gameAssets / "images/hud/notes";
  const auto tap = root / "tap", chain = root / "chain", hold = root / "hold";
  const auto loadStrip = [&](const ResourceId &folder, std::string_view prefix,
                             std::string_view suffix = "") {
    const auto load = [&](std::string_view part) {
      return renderer.loadImage(folder / std::format("{}-{}{}.png", prefix, part, suffix));
    };
    return NoteStrip{load("left"), load("body"), load("right")};
  };
  if (!holdPattern_.valid()) {
    holdPattern_ = renderer.loadImage(hold / "note-hold-pattern.png");
    tap_ = loadStrip(tap, "note-tap");
    chain_ = loadStrip(chain, "note-chain");
    chainEmblem_ = renderer.loadImage(chain / "note-chain-emblem.png");
    holdHead_ = loadStrip(hold, "note-hold-head");
    holdTail_ = loadStrip(hold, "note-hold-tail");
    holdRails_ = {renderer.loadImage(hold / "note-hold-rail-left.png"),
                  renderer.loadImage(hold / "note-hold-rail-right.png")};
  }
  if (chordCue && !holdChordFill_.valid()) {
    tapChord_ = loadStrip(tap, "note-tap", "-chord");
    holdChordHead_ = loadStrip(hold, "note-hold-head", "-chord");
    holdChordRails_ = {renderer.loadImage(hold / "note-hold-rail-left-chord.png"),
                       renderer.loadImage(hold / "note-hold-rail-right-chord.png")};
    holdChordFill_ = renderer.loadImage(hold / "note-hold-fill-chord.png");
  }
}
void NoteRenderer::prepareMeasureGuides(const Chart &chart) {
  measureGuideTimes_.clear();
  for (const auto *notes : {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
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
                                     const Chart &chart, double now,
                                     float dropSpeed, bool accel,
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
  const float sideInnerX = layout.sideLineCoreInnerX() * scale;
  const float pianoLeft =
      showLeft ? std::max(0.f, std::ceil(centerX - sideInnerX)) : 0.f;
  const float pianoRight =
      showRight ? std::min(width, std::floor(centerX + sideInnerX))
                : width;
  const auto screenY = [scale](float y) { return (540.f - y) * scale; };
  const float sideTop =
      screenY(layout.sideLine.center.y + layout.sideLine.size.y / 2);
  const float sideHeight = screenY(layout.pianoLineCoreTop()) - sideTop;
  constexpr float thickness = 3.f;
  const auto draw = [&](double time) {
    const float y = piano.at(time, now, 0).y;
    const float approach = (piano.start.y - y) / (piano.start.y - piano.end.y);
    const auto opacity =
        std::clamp(std::min(approach * 6.f, (1.f - approach) * 12.f), 0.f, 1.f);
    const auto color =
        Color::white().withAlpha(static_cast<Uint8>(opacity * 128.f));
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
    auto draw = [&](const Texture &tex, float x, float y, float w, float h,
                    float pivot = .5f) {
      sprite(renderer, tex, origin, side, x, y, w, h, pivot, {0, 0, 1, 1},
             {1, 1, 1, opacity});
    };
    const bool highlighted = !highlights.empty() && highlights[index] && !result;
    if (hold) {
      const auto back = movement.at(tail->time, now, perfectWindow);
      const bool holding = hit;
      const float distance = holding ? std::max(0.f, back.y - front.y)
                                     : std::max(68.f, back.y - front.y);
      const float frameHeight = std::max(0.f, distance - 67.9f);
      SDL_SetRenderTextureAddressMode(renderer.handle(),
                                      SDL_TEXTURE_ADDRESS_WRAP,
                                      SDL_TEXTURE_ADDRESS_WRAP);
      sprite(renderer, holdPattern_, origin, side, 18.5f, distance / 2.f,
             width - 37.f, distance, .5f, {0, 0, 1, distance / 180.f},
             {1, holding ? 1.6f : 1.f, 1, opacity * .5f});
      SDL_SetRenderTextureAddressMode(renderer.handle(),
                                      SDL_TEXTURE_ADDRESS_CLAMP,
                                      SDL_TEXTURE_ADDRESS_CLAMP);
      constexpr float railStart = 28.f;
      constexpr float chordLength = 180.f;
      if (highlighted && width > 37.f) {
        const float fillHeight = std::min(distance, chordLength);
        draw(holdChordFill_, 18.5f, fillHeight * .5f, width - 37.f,
             fillHeight);
      }
      const float accentHeight =
          highlighted ? std::min(frameHeight, chordLength - railStart) : 0.f;
      const float remaining = frameHeight - accentHeight;
      const auto drawRail = [&](const Texture &base, const Texture &accent,
                                float x) {
        if (accentHeight > 0) {
          draw(accent, x, railStart + accentHeight * .5f, 37, accentHeight);
        }
        if (remaining > 0) {
          draw(base, x, railStart + accentHeight + remaining * .5f, 37,
               remaining);
        }
      };
      drawRail(holdRails_[0], holdChordRails_[0], 0);
      drawRail(holdRails_[1], holdChordRails_[1], width - 37.f);
      draw(holdTail_.left, 0, distance, 37, 57, .7f);
      draw(holdTail_.body, 37, distance, width - 74.f, 57, .7f);
      draw(holdTail_.right, width - 37.f, distance, 37, 57, .7f);
      const auto &head = highlighted ? holdChordHead_ : holdHead_;
      draw(head.left, 0, 0, 37, 56);
      draw(head.body, 37, 0, width - 74.f, 56);
      draw(head.right, width - 37.f, 0, 37, 56);
    } else if (note.type == NoteType::Chain) {
      const float cap = chainCenterPattern ? 20.f : std::min(20.f, width * .5f);
      draw(chain_.left, 0, 0, cap, 33);
      if (chainCenterPattern) {
        const float half = width * .5f;
        draw(chain_.body, cap, 0, half - 60.f, 33);
        draw(chain_.body, half + 40.f, 0, half - 60.f, 33);
      } else if (width > 2 * cap) {
        draw(chain_.body, cap, 0, width - 2 * cap, 33);
      }
      draw(chain_.right, width - cap, 0, cap, 33);
      if (chainCenterPattern) {
        draw(chainEmblem_, width * .5f - 40.f, 0, 80, 78);
      }
    } else {
      const auto &tap = highlighted ? tapChord_ : tap_;
      draw(tap.left, 0, 0, 40, 48);
      draw(tap.body, 40, 0, width - 80.f, 48);
      draw(tap.right, width - 40.f, 0, 40, 48);
    }
  }
}
} // namespace dnx
