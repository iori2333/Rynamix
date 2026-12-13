#pragma once
#include "dnx/ui/layout.h"
#include "dnx/ui/typography.h"

namespace dnx::ui::screen {
inline render::Color opacity(render::Color color, float amount) {
  color.a *= amount;
  return color;
}

inline void image(render::Canvas &canvas, render::TextureView texture, Rect box,
                  render::Color tint = {}) {
  if (texture.valid())
    canvas.image(texture, {0, 0, float(texture.w), float(texture.h)}, box,
                 tint);
}

// Horizontal alignment uses advance. Vertical alignment stops at the baseline.
inline float line(render::Canvas &canvas, Point anchor, std::string_view text,
                  render::FontView font, render::Color color,
                  Align align = Align::Start) {
  if (text.empty() || !font.valid())
    return 0;
  const render::TextRun run{text, font, color};
  const auto metrics = canvas.measure(run);
  const TextLine box{font.inkBounds(text).y, metrics.baseline};
  if (align == Align::Center)
    anchor.x -= metrics.width / 2;
  else if (align == Align::End)
    anchor.x -= metrics.width;
  canvas.text({anchor.x, box.centeredY(anchor.y)}, run);
  return metrics.width;
}
} // namespace dnx::ui::screen
