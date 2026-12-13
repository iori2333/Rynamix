#include "dnx/grade_badge.h"
#include "assets/animation_values.h"
#include "dnx/theme.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace dnx {
void GradeBadge::load(Renderer &renderer, const Theme &theme, Grade grade) {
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
    badge.glow_ = readParticles(assets);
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
    const auto &lower = badge.glow_.profile.startColorMinimum;
    const auto &tint = badge.glow_.profile.startColor;
    badge.textColor_ =
        Color::rgb(channel(lower.r, tint.r), channel(lower.g, tint.g),
                   channel(lower.b, tint.b));
    return badge;
  });
}

void GradeBadge::draw(Renderer &renderer, Point center, float size,
                      double elapsed, float opacity) const {
  if (opacity <= 0 || !image_ || !image_->valid()) {
    return;
  }
  if (glowScale_ > 0 && glow_.profile.emission > 0) {
    const float scale = size / referenceSize_;
    const render::Point emitter{center.x + glowOffset_.x * scale,
                                center.y + glowOffset_.y * scale};
    const float glowScale = glowScale_ * scale;
    const double time = elapsed + (prewarm_ ? glow_.profile.maxLife : 0);
    const auto last =
        static_cast<std::int64_t>(std::floor(time * glow_.profile.emission));
    const auto first = std::max<std::int64_t>(
        0, static_cast<std::int64_t>(std::floor((time - glow_.profile.maxLife) *
                                                glow_.profile.emission)));
    particles_.clear();
    for (auto i = first; i <= last; ++i) {
      glow_.profile.append(
          particles_,
          static_cast<float>(time -
                             static_cast<double>(i) / glow_.profile.emission),
          static_cast<unsigned>(i + 17), emitter, {glowScale, glowScale},
          glowScale);
    }
    if (opacity < 1)
      for (auto &particle : particles_)
        particle.tint.a *= opacity;
    renderer.canvas().sprites(glow_.texture.view(), particles_, blend_);
  }
  renderer.drawTexture(
      *image_, center.x - size / 2, center.y - size / 2, size, size,
      Color::white().withAlpha(static_cast<uint8_t>(255 * opacity)));
}
} // namespace dnx
