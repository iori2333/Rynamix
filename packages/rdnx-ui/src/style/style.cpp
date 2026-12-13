#include "dnx/ui/style.h"
#include <algorithm>
#include <cmath>
#include <numbers>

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
  const float radius = std::min({6.f, b.w / 2, b.h / 2});
  const float inner = std::max(0.f, radius - thickness);
  const float left = b.x + radius, right = b.x + b.w - radius;
  const float top = b.y + radius, bottom = b.y + b.h - radius;
  const std::array centers{render::Point{right, bottom},
                           render::Point{left, bottom},
                           render::Point{left, top}, render::Point{right, top}};

  // Four quarter circles in clockwise order. Share the inner contour between
  // the fill and the outline so translucent cards have no overlap or gap.
  constexpr int steps = 4;
  constexpr int count = 4 * (steps + 1);
  static const auto directions = [] {
    std::array<render::Point, count> result;
    for (int i = 0; i < count; ++i) {
      const float angle =
          (i - i / (steps + 1)) * std::numbers::pi_v<float> / (2 * steps);
      result[i] = {std::cos(angle), std::sin(angle)};
    }
    return result;
  }();
  std::array<render::Vertex, 3 * count> vertices;
  std::array<int, 9 * count> indices;
  int used = 0;
  for (int i = 0; i < count; ++i) {
    const auto center = centers[i / (steps + 1)];
    const auto point = [&](float r) {
      return render::Point{center.x + r * directions[i].x,
                           center.y + r * directions[i].y};
    };
    vertices[i] = {point(inner), fill, {}};
    const int next = (i + 1) % count;
    if (i && next) {
      indices[used++] = 0;
      indices[used++] = i;
      indices[used++] = next;
    }
    if (thickness > 0) {
      vertices[count + i] = {point(inner), border, {}};
      vertices[2 * count + i] = {point(radius), border, {}};
      for (int index : {count + i, 2 * count + i, 2 * count + next, count + i,
                        2 * count + next, count + next})
        indices[used++] = index;
    }
  }
  canvas.triangles(std::span(vertices).first(thickness > 0 ? 3 * count : count),
                   std::span(indices).first(used));
}
} // namespace dnx::ui
