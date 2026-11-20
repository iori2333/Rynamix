#pragma once
#include "dnx/particles.h"

namespace dnx {
class GradeBadge {
public:
  void load(Renderer &renderer, char grade);
  void draw(Renderer &renderer, Point center, float size, double elapsed) const;
  Color textColor() const { return textColor_; }

private:
  char grade_ = '\0';
  Texture image_, light_;
  ParticleProfile glow_;
  Color textColor_;
};
} // namespace dnx
