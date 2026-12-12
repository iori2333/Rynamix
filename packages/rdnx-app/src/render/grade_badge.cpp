#include "dnx/grade_badge.h"
#include "animation_values.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace dnx {
void GradeBadge::load(Renderer &renderer, const GameplayTheme &theme,
                      Grade grade) {
  if (themeId_ == theme.id && grade == grade_)
    return;
  const auto symbol = std::string(1, std::to_underlying(grade));
  AnimationLoader loader(renderer);
  *this = theme.load("animations.grade." + symbol, [&](const ResourceId &file) {
    const auto assets = loader.load(file);
    const auto &data = assets.definition;
    GradeBadge badge;
    badge.themeId_ = theme.id;
    badge.grade_ = grade;
    badge.glow_ = ParticleProfile::read(assets);
    badge.image_ = assets.textures.at("badge");
    badge.referenceSize_ = animation::number(data.at("referenceSize"), 1);
    badge.glowOffset_ = animation::point(data.at("glowOffset"));
    badge.glowScale_ = animation::number(data.at("glowScale"), 0);
    badge.prewarm_ = data.at("prewarm").get<bool>();
    badge.blend_ = animation::blend(data);
    const auto mix = animation::number(data.at("textWhiteMix"), 0, 1);
    const auto channel = [mix](float low, float high) {
      return static_cast<int>(
          std::lround(255 * std::lerp((low + high) / 2, 1.f, mix)));
    };
    const auto &lower = badge.glow_.startColorMinimum;
    const auto &tint = badge.glow_.startColor;
    badge.textColor_ =
        Color::rgb(channel(lower.r, tint.r), channel(lower.g, tint.g),
                   channel(lower.b, tint.b));
    return badge;
  });
}

void GradeBadge::draw(Renderer &renderer, Point center, float size,
                      double elapsed) const {
  if (!image_ || !image_->valid()) {
    return;
  }
  if (glowScale_ > 0 && glow_.emission > 0) {
    const float scale = size / referenceSize_;
    const float worldScale = 1080.f / renderer.logicalH();
    const Point emitter{center.x * worldScale - 960 + glowOffset_.x * scale,
                        540 - center.y * worldScale + glowOffset_.y * scale};
    const float glowScale = glowScale_ * scale;
    const double time = elapsed + (prewarm_ ? glow_.maxLife : 0);
    const auto last =
        static_cast<std::int64_t>(std::floor(time * glow_.emission));
    const auto first = std::max<std::int64_t>(
        0, static_cast<std::int64_t>(
               std::floor((time - glow_.maxLife) * glow_.emission)));
    SDL_SetTextureBlendMode(glow_.texture->tex, blend_);
    for (auto i = first; i <= last; ++i) {
      glow_.draw(
          renderer,
          static_cast<float>(time - static_cast<double>(i) / glow_.emission),
          static_cast<unsigned>(i + 17), emitter, {glowScale, glowScale},
          glowScale);
    }
    SDL_SetTextureBlendMode(glow_.texture->tex, SDL_BLENDMODE_BLEND);
  }
  renderer.drawTexture(*image_, center.x - size / 2, center.y - size / 2, size,
                       size);
}
} // namespace dnx
