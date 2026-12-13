#pragma once
#include "dnx/game/model.h"
#include "dnx/particles.h"
#include "dnx/render.h"

namespace dnx {
struct Theme;
class GradeBadge {
public:
  void load(Renderer &renderer, const Theme &theme, Grade grade);
  void draw(Renderer &renderer, Point center, float size, double elapsed,
            float opacity = 1) const;
  Color textColor() const { return textColor_; }

private:
  mutable std::vector<render::Sprite> particles_;
  std::string themeId_;
  Grade grade_{};
  std::shared_ptr<Texture> image_;
  ParticleAsset glow_;
  Color textColor_;
  float referenceSize_ = 1, glowScale_ = 1;
  Point glowOffset_{};
  bool prewarm_ = false;
  render::BlendMode blend_ = render::BlendMode::Alpha;
};
} // namespace dnx
