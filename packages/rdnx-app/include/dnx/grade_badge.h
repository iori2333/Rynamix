#pragma once
#include "dnx/model.h"
#include "dnx/particles.h"

namespace dnx {
class GradeBadge {
public:
  void load(Renderer &renderer, Grade grade);
  void draw(Renderer &renderer, Point center, float size, double elapsed) const;
  Color textColor() const { return textColor_; }

private:
  Grade grade_{};
  Texture image_, light_;
  ParticleProfile glow_;
  Color textColor_;
};
} // namespace dnx
