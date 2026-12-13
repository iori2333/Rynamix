#pragma once

#include <algorithm>
#include <array>

#include <dnx/ui/component.h>

namespace dnx::ui {
// Both offsets are relative to the drawing origin. Descenders can occupy
// the space below the baseline without pushing the next line down.
struct TextLine {
  float top = 0, baseline = 0;

  constexpr float heightAboveBaseline() const {
    return std::max(0.f, baseline - top);
  }

  constexpr float centeredY(float center) const {
    return center + heightAboveBaseline() / 2 - baseline;
  }
};

inline TextLine textLine(render::FontView font, std::string_view text,
                         float baseline) {
  if (text.empty()) {
    return {};
  }
  if (!font.valid()) {
    return {0, baseline};
  }
  const auto ink = font.inkBounds(text);
  return ink.h > 0 ? TextLine{ink.y, baseline} : TextLine{};
}

inline render::TextMetrics fitText(const Layout &layout, std::string_view text,
                                   TextSize role, float width,
                                   render::FontView font, render::Font &fitted,
                                   float overflowScale = 1) {
  fitted = {};
  const float size = Style::size(role);
  const auto metrics = layout.measureText({text, font}, size);
  if (!font.valid() || metrics.width <= width || width <= 0) {
    return metrics;
  }

  const float smaller =
      std::max(1.f, size * overflowScale * width / metrics.width);
  fitted = font.resized(smaller);
  return layout.measureText({text, fitted.view()}, smaller);
}

enum class TextSpacing { Regular, Compact };

// Returns the drawing origins, in logical units, for a centered pair.
constexpr std::array<float, 2>
textPairY(TextLine first, TextLine second, float center,
          TextSpacing spacing = TextSpacing::Regular) {
  const float a = first.heightAboveBaseline(), b = second.heightAboveBaseline();
  const float gap =
      a > 0 && b > 0 ? (spacing == TextSpacing::Compact ? 12.f : 16.f) : 0.f;
  return {first.centeredY(center - (b + gap) / 2),
          second.centeredY(center + (a + gap) / 2)};
}

// Horizontal alignment uses advance. Vertical alignment stops at the baseline.
inline float drawLine(render::Canvas &canvas, Point anchor,
                      std::string_view text, render::FontView font,
                      render::Color color, Align align = Align::Start) {
  if (text.empty() || !font.valid()) {
    return 0;
  }
  const render::TextRun run{text, font, color};
  const auto metrics = canvas.measure(run);
  const auto box = textLine(font, text, metrics.baseline);
  if (align == Align::Center) {
    anchor.x -= metrics.width / 2;
  } else if (align == Align::End) {
    anchor.x -= metrics.width;
  }
  canvas.text({anchor.x, box.centeredY(anchor.y)}, run);
  return metrics.width;
}
} // namespace dnx::ui
