#include "dnx/note_renderer.h"
#include "dnx/resources.h"
#include <algorithm>
#include <format>

namespace dnx {
namespace {
// Coordinates here are note-local: X spans the note, Y follows its travel axis.
void sprite(Renderer &renderer, const Texture &texture, Point origin,
            NoteSide side, float x, float y, float width, float height,
            float pivotY = .5f, SDL_FRect uv = {0, 0, 1, 1},
            SDL_FColor tint = {1, 1, 1, 1}) {
  const float scale = static_cast<float>(renderer.logicalH()) / 1080.f;
  auto screen = [&](float dx, float dy) {
    Point p = side == NoteSide::Center ? Point{origin.x + dx, origin.y + dy}
                                       : Point{origin.x - dy, origin.y + dx};
    if (side == NoteSide::Left) {
      p.x = -p.x;
    }
    return SDL_FPoint{(p.x + 960.f) * scale, (540.f - p.y) * scale};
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
void NoteRenderer::load(Renderer &renderer) {
  auto load = [&](std::string_view name) {
    return renderer.loadImage((gameAssets / "images/hud") / name);
  };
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
void NoteRenderer::draw(Renderer &renderer, std::span<const Note> notes,
                        NoteSide side, const Layout &layout, double now,
                        float perfectWindow, const ViewerSettings &settings,
                        float barPerMin,
                        std::span<const NoteJudgment> judgments,
                        NoteLayer layer, double playbackRate) const {
  const float dropSpeed = normalizedDropSpeed(settings.scrollSpeed, barPerMin);
  for (const auto &note : notes) {
    if (note.type == NoteType::Sub || note.type == NoteType::Bar) {
      continue;
    }
    const auto result = judgments[&note - notes.data()].result;
    const bool hit = result && *result != Judgment::Miss;
    const bool hold = note.type == NoteType::Hold;
    if (hold != (layer == NoteLayer::Hold)) {
      continue;
    }
    const bool center = side == NoteSide::Center;
    const auto prefab =
        center ? (hold ? "PianoNoteHold/FrontNote" : "PianoNoteNormal")
               : (hold ? "PadHoldNote/FrontNote" : "PadNormalNote");
    auto movement = layout.movement(prefab);
    // CMP_RegionPad.setNoteList replaces the serialized speeds at runtime.
    movement.enterSpeed = movement.exitSpeed = 2.f * dropSpeed;
    const auto start = noteStart(note, side, layout.pianoWidth());
    const auto width = noteWidth(note, side, layout.pianoWidth());
    const auto tail =
        hold ? std::ranges::find(notes, note.subId, &Note::id) : notes.end();
    const double endTime = hold ? tail->time : note.time;
    if (endTime < now - .5 * perfectWindow - 1.0 / movement.exitSpeed) {
      continue;
    }
    if (note.time > now + 1.0 / movement.enterSpeed) {
      continue;
    }
    const NoteJudgment *holdMiss = nullptr;
    if (hold) {
      const auto &tailState = judgments[tail - notes.begin()];
      if (result == Judgment::Miss) {
        holdMiss = &judgments[&note - notes.data()];
      } else if (tailState.result == Judgment::Miss) {
        holdMiss = &tailState;
      }
      if (hit && tailState.result && *tailState.result != Judgment::Miss &&
          now >= endTime) {
        continue;
      }
    } else if (hit && now >= endTime) {
      continue;
    }
    auto front = movement.at(
        note.time,
        hit && hold ? std::min(now, static_cast<double>(note.time)) : now,
        perfectWindow);
    if (center || hold) {
      front.x = start;
    } else {
      front.y = start;
    }
    // Local 90-degree hold rotation has the same world axes as the normal side
    // note.
    Point origin = hold && !center ? Point{-front.y, front.x} : front;
    float opacity = 1.f;
    if (!center && hold) {
      if (holdMiss) {
        const double seconds =
            (now - holdMiss->time) * 60 / barPerMin / playbackRate;
        opacity = 1 - std::clamp(static_cast<float>(seconds * 2), 0.f, 1.f);
      } else if (!hit) {
        const float enterT =
            static_cast<float>(1 - (note.time - now) * movement.enterSpeed);
        opacity = .8f * std::sqrt(std::max(0.f, enterT)) + .2f;
      }
    } else if (!center && !hold) {
      const float enterT =
          static_cast<float>(1 - (note.time - now) * movement.enterSpeed);
      if (now - .5 * perfectWindow > note.time) {
        opacity = 1 - std::clamp(static_cast<float>((now - note.time) *
                                                    movement.exitSpeed),
                                 0.f, 1.f);
      } else {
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
    if (hold) {
      const auto back = movement.at(tail->time, now, perfectWindow);
      const bool holding = hit && now >= note.time;
      const float distance = holding ? std::max(0.f, back.y - front.y)
                                     : std::max(68.f, back.y - front.y);
      const float frameHeight = std::max(0.f, distance - 67.9f);
      SDL_SetRenderTextureAddressMode(renderer.handle(),
                                      SDL_TEXTURE_ADDRESS_WRAP,
                                      SDL_TEXTURE_ADDRESS_WRAP);
      sprite(renderer, holdPattern_, origin, side, 18.5f, distance / 2.f,
             width - 37.f, distance, .5f, {0, 0, 1, distance / 180.f},
             {1, holding && !holdMiss ? 1.6f : 1.f, 1, opacity});
      SDL_SetRenderTextureAddressMode(renderer.handle(),
                                      SDL_TEXTURE_ADDRESS_CLAMP,
                                      SDL_TEXTURE_ADDRESS_CLAMP);
      draw(hold_[3], 0, 28.f + frameHeight / 2.f, 37, frameHeight);
      draw(hold_[5], width - 37.f, 28.f + frameHeight / 2.f, 37, frameHeight);
      draw(hold_[6], 0, distance, 37, 57, .7f);
      draw(hold_[7], 37, distance, width - 74.f, 57, .7f);
      draw(hold_[8], width - 37.f, distance, 37, 57, .7f);
      draw(hold_[0], 0, 0, 37, 56);
      draw(hold_[1], 37, 0, width - 74.f, 56);
      draw(hold_[2], width - 37.f, 0, 37, 56);
    } else if (note.type == NoteType::Chain) {
      const float half = width / 2.f;
      draw(chain_[0], 0, 0, 20, 33);
      draw(chain_[1], 20, 0, half - 60.f, 33);
      draw(chain_[1], half + 40.f, 0, half - 60.f, 33);
      draw(chain_[3], width - 20.f, 0, 20, 33);
      draw(chain_[2], half - 40.f, 0, 80, 78);
    } else {
      draw(tap_[0], 0, 0, 40, 48);
      draw(tap_[1], 40, 0, width - 80.f, 48);
      draw(tap_[2], width - 40.f, 0, 40, 48);
    }
  }
}
} // namespace dnx
