#include "dnx/grade_badge.h"
#include "dnx/json.h"
#include <algorithm>
#include <cmath>
#include <format>

namespace dnx {
void GradeBadge::load(Renderer &renderer, char grade) {
  if (grade == grade_) {
    return;
  }
  static const auto profiles =
      readJson(gameAssets / "data/hud" / "grade_effects.json");
  const auto profile = profiles.find(std::string(1, grade));
  if (profile == profiles.end()) {
    grade_ = grade;
    image_ = {};
    textColor_ = Color::white();
    return;
  }
  image_ = renderer.loadImage(gameAssets / "images/hud" /
                              std::format("grade_{}.png", grade));
  if (!light_.valid()) {
    light_ = renderer.loadImage(gameAssets / "images/hud" / "grade_light.png");
    SDL_SetTextureBlendMode(light_.tex, SDL_BLENDMODE_ADD);
  }
  glow_ = ParticleProfile::read(*profile);
  const auto tint = glow_.startColor;
  const auto lower = glow_.randomStartColor ? glow_.startColorMinimum : tint;
  const auto channel = [](float low, float high) {
    return static_cast<int>(
        std::lround(255 * std::lerp((low + high) / 2, 1.f, .55f)));
  };
  textColor_ = Color::rgb(channel(lower.r, tint.r), channel(lower.g, tint.g),
                         channel(lower.b, tint.b));
  grade_ = grade;
}

void GradeBadge::draw(Renderer &renderer, Point center, float size,
                      double elapsed) const {
  if (!image_.valid()) {
    return;
  }
  const float scale = size / 360;
  const float worldScale = 1080.f / renderer.logicalH();
  // The result screen places the glow slightly above the sprite center.
  const Point emitter{center.x * worldScale - 960,
                      540 - center.y * worldScale + 33 * scale};
  const Point glowScale{.8f * scale, .8f * scale};
  const double time = elapsed + glow_.maxLife;
  const int last = static_cast<int>(std::floor(time * glow_.emission));
  const int first = std::max(
      0, static_cast<int>(std::floor((time - glow_.maxLife) * glow_.emission)));
  for (int i = first; i <= last; ++i) {
    glow_.draw(renderer, light_, static_cast<float>(time - i / glow_.emission),
               static_cast<unsigned>(i + 17), emitter, glowScale, glowScale.x);
  }
  renderer.drawTexture(image_, center.x - size / 2, center.y - size / 2, size,
                       size);
}
} // namespace dnx
