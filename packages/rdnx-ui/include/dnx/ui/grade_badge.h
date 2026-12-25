#pragma once

#include <dnx/render/canvas.h>
#include <dnx/render/composition.h>

namespace dnx::ui {
// Animated overlay drawn independently of the retained score panel.
class GradeBadge {
public:
  render::AnimationComposition composition;
  render::TextureView icon() const;
  render::Color textColor() const;
  void draw(render::Canvas &, render::Rect bounds, double elapsed,
            float opacity = 1) const;

private:
  mutable render::CompositionRenderer renderer_;
};
} // namespace dnx::ui
