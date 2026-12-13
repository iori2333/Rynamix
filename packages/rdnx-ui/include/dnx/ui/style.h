#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>

#include <dnx/render/canvas.h>

namespace dnx::ui {
enum class TextSize {
  Small,
  Caption,
  Body,
  Heading,
  Title,
  Display,
  Score,
  Count
};

inline render::Color opacity(render::Color color, float factor) {
  color.a *= factor;
  return color;
}

struct ButtonState {
  bool enabled, pressed, selected, hovered, iconOnly;
};

struct ButtonVisual {
  render::Color background, icon;
  bool underline;
};

class IconCache;

struct Style {
  std::weak_ptr<IconCache> icons;
  ButtonVisual buttonVisual(ButtonState state) const;
  void drawUnderline(render::Canvas &canvas, render::Rect bounds) const;
  // Fonts owns the faces. Styles only borrow the selected sizes.
  static constexpr std::array<float, static_cast<std::size_t>(TextSize::Count)>
      sizes{18, 24, 30, 36, 48, 60, 120};
  std::array<render::FontView, sizes.size()> fonts, titleFonts;

  const render::FontView &titleFont(TextSize role) const {
    const auto &face = titleFonts[static_cast<std::size_t>(role)];
    return face.valid() ? face : font(role);
  }

  static constexpr float size(TextSize role) {
    return sizes[static_cast<std::size_t>(role)];
  }

  static constexpr float lineHeight(TextSize role,
                                    const render::TextMetrics &metrics) {
    return std::max(size(role), metrics.lineHeight);
  }

  const render::FontView &font(TextSize role) const {
    return fonts[static_cast<std::size_t>(role)];
  }

  float horizontalInset = .05f, verticalInset = .06f;
  float gap = 24, titleGap = 30, buttonPadding = 24, controlHeight = 72;
  float underlineHeight = 3;
  float minTouch = 0, scrollWidth = 12, minThumb = 36, iconSize = 48,
        iconTarget = 108;
  render::Color panel{.025f, .055f, .085f, .98f};
  render::Color hover{.16f, .29f, .32f, .8f};
  render::Color selected{.12f, .37f, .42f, .84f};
  render::Color track{.065f, .10f, .14f, 1};
  render::Color thumb{.68f, .79f, .85f, .6f};
  render::Color primary{237.f / 255, 247.f / 255, 251.f / 255, 1};
  render::Color muted{151.f / 255, 178.f / 255, 192.f / 255, 1};
  render::Color disabled{112.f / 255, 138.f / 255, 156.f / 255, 1};
  render::Color accent{149.f / 255, 237.f / 255, 239.f / 255, 1};
  render::Color gold{1, 221.f / 255, 153.f / 255, 1};
  render::Color success{143.f / 255, 237.f / 255, 172.f / 255, 1};
  render::Color warning{1, 133.f / 255, 150.f / 255, 1};
  render::Color onLight{6.f / 255, 42.f / 255, 53.f / 255, 1};
  render::Color divider{204.f / 255, 235.f / 255, 247.f / 255, 45.f / 255};
  render::Color card{7.f / 255, 14.f / 255, 24.f / 255, 155.f / 255};
  render::Color resultPanel{7.f / 255, 16.f / 255, 27.f / 255, 145.f / 255};
  render::Color previewPanel{13.f / 255, 23.f / 255, 34.f / 255, 128.f / 255};
  render::Color button{9.f / 255, 17.f / 255, 28.f / 255, 165.f / 255};
  render::Color pressed{105.f / 255, 222.f / 255, 230.f / 255, 80.f / 255};
};
} // namespace dnx::ui
