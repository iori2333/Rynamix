#include "dnx/grade_badge.h"
#include "dnx/gameplay_theme.h"
#include "dnx/json.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace dnx {
void GradeBadge::load(Renderer &renderer, const GameplayTheme &theme,
                      Grade grade) {
  if (themeId_ == theme.id && grade == grade_)
    return;
  const auto symbol = std::string(1, std::to_underlying(grade));
  if (grade == Grade::O) {
    glow_ = theme.load("animation.gradeO", [](const ResourceId &file) {
      return ParticleProfile::read(readJson(file));
    });
  } else {
    glow_ = theme.load("animation.gradeCommon", [&](const ResourceId &file) {
      const auto common = readJson(file);
      auto profile = ParticleProfile::read(common);
      const auto &tint = common.at("colors").at(symbol);
      const auto color = [](const auto &rgb, float alpha) -> SDL_FColor {
        return {rgb.at(0), rgb.at(1), rgb.at(2), alpha};
      };
      profile.startColorMinimum =
          color(tint.at("min"), profile.startColorMinimum.a);
      profile.startColor = color(tint.at("max"), profile.startColor.a);
      return profile;
    });
  }
  image_ = theme.image(renderer, "grade." + symbol);
  if (themeId_ != theme.id) {
    light_ = theme.image(renderer, "grade.light");
    SDL_SetTextureBlendMode(light_.tex, SDL_BLENDMODE_ADD);
    themeId_ = theme.id;
  }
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
