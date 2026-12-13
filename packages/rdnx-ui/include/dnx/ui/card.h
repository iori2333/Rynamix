#pragma once

#include <dnx/ui/style.h>

namespace dnx::ui {
struct Card {
  render::Color fill;
  render::Color border{};
  float thickness = 0;
  void draw(render::Canvas &, render::Rect bounds) const;
  static render::Color tinted(render::Color base, render::Color tint,
                              float weight);
};

struct SelectableCard {
  render::Color tint;
  bool selected, hovered;
  void draw(render::Canvas &, const Style &, render::Rect bounds) const;
};
} // namespace dnx::ui
