#include <algorithm>
#include <cmath>

#include <dnx/ui/style.h>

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

} // namespace dnx::ui
