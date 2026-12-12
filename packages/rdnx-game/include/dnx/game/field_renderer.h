#pragma once
#include "dnx/game/judgment.h"
#include "dnx/game/playfield_visuals.h"
#include "dnx/game/side_cue.h"
#include "dnx/render/canvas.h"

namespace dnx::game {
enum class SliderLayer { Frame, Body };
class FieldRenderer {
public:
  void update(const Chart &chart, double now, double dt, float scrollSpeed);
  void seek(const Chart &chart, double now, float scrollSpeed);
  void draw(render::Canvas &renderer, const FieldVisuals &field,
            const FieldAnimations &animations, const FieldLayout &layout,
            const Chart &chart, double now, Judgment judgment,
            bool apFcIndicator = true) const;
  void drawSliders(render::Canvas &renderer, const FieldVisuals &field,
                   const FieldLayout &layout, const Chart &chart,
                   SliderLayer layer, std::array<float, 2> positions) const;

private:
  std::array<SideCue, 2> cues_;
};
} // namespace dnx::game
