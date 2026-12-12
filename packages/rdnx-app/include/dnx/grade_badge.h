#pragma once
#include "dnx/model.h"
#include "dnx/particles.h"

namespace dnx {
struct GameplayTheme;
class GradeBadge {
public:
  void load(Renderer &renderer, const GameplayTheme &theme, Grade grade);
  void draw(Renderer &renderer, Point center, float size, double elapsed) const;
  Color textColor() const { return textColor_; }

private:
  std::string themeId_;
  Grade grade_{};
  std::shared_ptr<Texture> image_;
  ParticleProfile glow_;
  Color textColor_;
};
} // namespace dnx
