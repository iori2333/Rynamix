#include "dnx/note_renderer.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace dnx {
namespace {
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
  const auto root = gameAssets / "images/hud";
  const auto load = [&](std::string_view name) {
    return renderer.loadImage(root / name);
  };
  if (!holdPattern_.valid()) {
    holdPattern_ = load("_mp_notes_hold_pattern.png");
    tap_[0] = load("_mp_noteN_l.png");
    tap_[1] = load("_mp_noteN_m.png");
    tap_[2] = load("_mp_noteN_r.png");
    chain_[0] = load("_mp_noteC_l.png");
    chain_[1] = load("_mp_noteC_lm.png");
    chain_[2] = load("_mp_noteC_c.png");
    chain_[3] = load("_mp_noteC_r.png");
    for (int i : {0, 1, 2, 3, 5, 6, 7, 8}) {
      hold_[i] = load(std::format("_mp_noteH_{}.png", i + 1));
    }
  }
  if (chordCue && !holdChordFill_.valid()) {
    tapChord_[0] = load("_mp_noteN_l_chord.png");
    tapChord_[1] = load("_mp_noteN_m_chord.png");
    tapChord_[2] = load("_mp_noteN_r_chord.png");
    constexpr std::array chordParts{1, 2, 3, 4, 6};
    for (std::size_t i = 0; i < chordParts.size(); ++i) {
      holdChord_[i] = load(std::format("_mp_noteH_{}_chord.png", chordParts[i]));
    }
    holdChordFill_ = load("_mp_notes_hold_chord_fill.png");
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
  const auto prefab =
      center ? (hold ? "PianoNoteHold/FrontNote" : "PianoNoteNormal")
             : (hold ? "PadHoldNote/FrontNote" : "PadNormalNote");
  auto movement = layout.movement(prefab);
  // CMP_RegionPad.setNoteList replaces the serialized speeds at runtime.
  movement.enterSpeed = movement.exitSpeed = 2.f * dropSpeed;
  movement.accel = accel;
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
      drawRail(hold_[3], holdChord_[3], 0);
      drawRail(hold_[5], holdChord_[4], width - 37.f);
      draw(hold_[6], 0, distance, 37, 57, .7f);
      draw(hold_[7], 37, distance, width - 74.f, 57, .7f);
      draw(hold_[8], width - 37.f, distance, 37, 57, .7f);
      draw(highlighted ? holdChord_[0] : hold_[0], 0, 0, 37, 56);
      draw(highlighted ? holdChord_[1] : hold_[1], 37, 0, width - 74.f, 56);
      draw(highlighted ? holdChord_[2] : hold_[2], width - 37.f, 0, 37, 56);
    } else if (note.type == NoteType::Chain) {
      const float cap = chainCenterPattern ? 20.f : std::min(20.f, width * .5f);
      draw(chain_[0], 0, 0, cap, 33);
      if (chainCenterPattern) {
        const float half = width * .5f;
        draw(chain_[1], cap, 0, half - 60.f, 33);
        draw(chain_[1], half + 40.f, 0, half - 60.f, 33);
      } else if (width > 2 * cap) {
        draw(chain_[1], cap, 0, width - 2 * cap, 33);
      }
      draw(chain_[3], width - cap, 0, cap, 33);
      if (chainCenterPattern) {
        draw(chain_[2], width * .5f - 40.f, 0, 80, 78);
      }
    } else {
      const auto &tap = highlighted ? tapChord_ : tap_;
      draw(tap[0], 0, 0, 40, 48);
      draw(tap[1], 40, 0, width - 80.f, 48);
      draw(tap[2], width - 40.f, 0, 40, 48);
    }
  }
}
} // namespace dnx
