#include "dnx/ui/style.h"
#include <algorithm>
#include <cmath>

namespace dnx::ui {
ButtonVisual Style::buttonVisual(ButtonState state) const {
  const bool transparent = state.iconOnly && !state.pressed && !state.hovered;
  const auto background = transparent      ? render::Color{0, 0, 0, 0}
                          : !state.enabled ? track
                          : state.pressed  ? pressed
                          : state.selected ? selected
                          : state.hovered  ? hover
                                           : button;
  return {background, state.enabled ? primary : disabled,
          state.enabled && state.selected};
}
void Style::drawUnderline(render::Canvas &canvas, render::Rect bounds) const {
  // Round the thickness once so controls on different rows match at any DPI.
  const auto view = canvas.viewport();
  const float scale = view.bounds.h / view.logical.height;
  const float pixels = std::max(1.f, std::round(underlineHeight * scale));
  const float height = std::min(bounds.h, pixels / scale);
  canvas.fillRect({bounds.x, bounds.y + bounds.h - height, bounds.w, height},
                  accent);
}

void Style::drawCard(render::Canvas &canvas, render::Rect b, render::Color fill,
                     render::Color border, float thickness) const {
  if (b.w <= 0 || b.h <= 0)
    return;
  if (thickness <= 0) {
    canvas.fillRect(b, fill);
    return;
  }
  if (2 * thickness >= std::min(b.w, b.h)) {
    canvas.fillRect(b, border);
    return;
  }

  // Keep translucent fills and borders disjoint, including at the corners.
  const render::Rect inner{b.x + thickness, b.y + thickness,
                           b.w - 2 * thickness, b.h - 2 * thickness};
  canvas.fillRect(inner, fill);
  canvas.fillRect({b.x, b.y, b.w, thickness}, border);
  canvas.fillRect({b.x, inner.y + inner.h, b.w, thickness}, border);
  canvas.fillRect({b.x, inner.y, thickness, inner.h}, border);
  canvas.fillRect({inner.x + inner.w, inner.y, thickness, inner.h}, border);
}
} // namespace dnx::ui
