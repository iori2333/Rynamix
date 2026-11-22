#pragma once
#include "dnx/judgment.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include <array>
#include <span>

namespace dnx {
enum class NoteLayer { Hold, Regular };
class NoteRenderer {
public:
  void load(Renderer &renderer);
  void draw(Renderer &renderer, std::span<const Note> notes, NoteSide side,
            const Layout &layout, double now, float perfectWindow,
            float dropSpeed, float barPerMin,
            std::span<const NoteJudgment> judgments, NoteLayer layer,
            double playbackRate, bool accel) const;

private:
  std::array<Texture, 3> tap_;
  std::array<Texture, 4> chain_;
  std::array<Texture, 9> hold_;
  Texture holdPattern_;
};
} // namespace dnx
