#include "dnx/grade_badge.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace dnx {
void GradeBadge::load(Renderer &renderer, const GameplayTheme &theme,
                      Grade grade) {
  if (themeId_ == theme.id && grade == grade_)
    return;
  const auto symbol = std::string(1, std::to_underlying(grade));
  AnimationLoader loader(renderer);
  auto [profile, badge] =
      theme.load("animations.grade." + symbol, [&](const ResourceId &file) {
        const auto assets = loader.load(file);
        return std::pair{ParticleProfile::read(assets),
                         assets.textures.at("badge")};
      });
  glow_ = std::move(profile);
  image_ = std::move(badge);
  themeId_ = theme.id;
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
  if (!image_ || !image_->valid()) {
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
  SDL_SetTextureBlendMode(glow_.texture->tex, SDL_BLENDMODE_ADD);
  for (int i = first; glow_.emission > 0 && i <= last; ++i) {
    glow_.draw(renderer, static_cast<float>(time - i / glow_.emission),
               static_cast<unsigned>(i + 17), emitter, glowScale, glowScale.x);
  }
  SDL_SetTextureBlendMode(image_->tex, SDL_BLENDMODE_BLEND);
  renderer.drawTexture(*image_, center.x - size / 2, center.y - size / 2, size,
                       size);
}
} // namespace dnx
