#pragma once

#include <dnx/render/canvas.h>
#include <dnx/render/particles.h>

namespace dnx::ui {
// Animated overlay drawn independently of the retained score panel.
class GradeBadge {
public:
  render::Texture image, glow;
  render::ParticleProfile profile;
  float referenceSize = 1, glowScale = 1;
  render::Point glowOffset{};
  bool prewarm = false;
  render::BlendMode blend = render::BlendMode::Alpha;
  float textWhiteMix = 0;
  render::Color textColor() const;
  void draw(render::Canvas &, render::Rect bounds, double elapsed,
            float opacity = 1) const;

private:
  mutable std::vector<render::Sprite> particles_;
};
} // namespace dnx::ui
