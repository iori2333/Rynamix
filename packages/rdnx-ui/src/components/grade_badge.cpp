#include <algorithm>
#include <cmath>

#include <dnx/ui/grade_badge.h>
#include <dnx/ui/image.h>

namespace dnx::ui {
render::Color GradeBadge::textColor() const {
  const auto channel = [&](float low, float high) {
    return std::round(255 * std::lerp((low + high) / 2, 1.f, textWhiteMix)) /
           255.f;
  };
  const auto &lower = profile.startColorMinimum;
  const auto &upper = profile.startColor;
  return {channel(lower.r, upper.r), channel(lower.g, upper.g),
          channel(lower.b, upper.b), 1};
}

void GradeBadge::draw(render::Canvas &canvas, render::Rect box, double elapsed,
                      float opacity) const {
  if (opacity <= 0 || !image.valid()) {
    return;
  }

  const float size = box.w;
  const render::Point center{box.x + size / 2, box.y + box.h / 2};

  if (glowScale > 0 && profile.emission > 0) {
    const float scale = size / referenceSize;
    const render::Point emitter{center.x + glowOffset.x * scale,
                                center.y + glowOffset.y * scale};
    const float scaleFactor = glowScale * scale;
    const double time = elapsed + (prewarm ? profile.maxLife : 0);
    const auto last =
        static_cast<std::int64_t>(std::floor(time * profile.emission));
    const auto first = std::max<std::int64_t>(
        0, static_cast<std::int64_t>(
               std::floor((time - profile.maxLife) * profile.emission)));
    particles_.clear();

    for (auto i = first; i <= last; ++i) {
      profile.append(
          particles_,
          static_cast<float>(time - static_cast<double>(i) / profile.emission),
          static_cast<unsigned>(i + 17), emitter, {scaleFactor, scaleFactor},
          scaleFactor);
    }

    if (opacity < 1) {
      for (auto &particle : particles_) {
        particle.tint.a *= opacity;
      }
    }

    canvas.sprites(glow.view(), particles_, blend);
  }

  Image{image.view(), {1, 1, 1, opacity}}.draw(
      canvas, {box.x, center.y - size / 2, size, size});
}
} // namespace dnx::ui
