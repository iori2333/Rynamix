#pragma once

#include <dnx/render/canvas.h>

namespace dnx::ui {
struct Image {
  enum class Fit { Stretch, Contain, Width };
  render::TextureView texture;
  render::Color tint{};
  void draw(render::Canvas &, render::Rect box, Fit fit = Fit::Stretch) const;
};
} // namespace dnx::ui
