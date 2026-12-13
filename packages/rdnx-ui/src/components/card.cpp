#include <cmath>

#include <dnx/ui/card.h>

namespace dnx::ui {
using render::Rect;

void Card::draw(render::Canvas &canvas, Rect b) const {
  if (b.w <= 0 || b.h <= 0) {
    return;
  }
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

// Combine the dark base and tint before drawing to avoid a second fill.
render::Color Card::tinted(render::Color base, render::Color tint,
                           float weight) {
  const float alpha = weight + base.a * (1 - weight);
  if (alpha <= 0) {
    return base;
  }
  const float t = weight / alpha;
  return {std::lerp(base.r, tint.r, t), std::lerp(base.g, tint.g, t),
          std::lerp(base.b, tint.b, t), alpha};
}

void SelectableCard::draw(render::Canvas &canvas, const Style &style,
                          Rect b) const {
  auto base = style.card;
  if (selected) {
    base.a = 215.f / 255;
  }
  const float weight = (selected ? 46 : hovered ? 30 : 12) / 255.f;
  const auto fill = Card::tinted(base, tint, weight);
  Card{fill, tint, selected ? 2.25f : 0.f}.draw(canvas, b);
  if (selected) {
    const float x = b.x + b.w - 12, y = b.y + 12;
    const render::Vertex corner[] = {{{x - 10.5f, y}, tint, {}},
                                     {{x, y}, tint, {}},
                                     {{x, y + 10.5f}, tint, {}}};
    constexpr int indices[] = {0, 1, 2};
    canvas.triangles(corner, indices);
  }
}
} // namespace dnx::ui
