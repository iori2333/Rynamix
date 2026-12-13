#pragma once
#include "dnx/ui/component.h"
#include <string_view>

namespace dnx::ui {
struct Stat {
  std::string_view label, value;
  render::Color labelColor, valueColor;
};

// Anchor the first column at its left edge, midway between the two rows.
struct StatGroup {
  TextSize valueSize;
  static constexpr float rowSpacing = 42;
  void draw(render::Canvas &, const Style &, Point origin, float width,
            std::span<const Stat> columns) const;
};
} // namespace dnx::ui
