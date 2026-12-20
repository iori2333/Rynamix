#pragma once

#include <vector>

#include <dnx/render/canvas.h>
#include <dnx/render/particles.h>

namespace dnx::ui {
// Animated overlay drawn independently of the retained score panel.
class GradeBadge {
public:
  struct Layer {
    render::Texture texture;
    render::ParticleProfile profile;
    render::Point glowOffset{};
    float glowScale = 1;
    bool prewarm = false;
    render::BlendMode blend = render::BlendMode::Alpha;
    int order = 0;
  };

  render::Texture image, glow;
  render::ParticleProfile profile;
  std::vector<Layer> extraLayers;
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
