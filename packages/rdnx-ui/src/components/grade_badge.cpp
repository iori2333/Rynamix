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
  const float scale = size / referenceSize;

  const auto drawLayer = [&](const render::TextureView &texture,
                             const render::ParticleProfile &layerProfile,
                             render::Point offset, float layerGlowScale,
                             bool layerPrewarm, render::BlendMode layerBlend,
                             unsigned seedOffset) {
    if (layerGlowScale <= 0 || layerProfile.emission <= 0 || !texture.valid()) {
      return;
    }

    const render::Point emitter{center.x + offset.x * scale,
                                center.y + offset.y * scale};
    const float scaleFactor = layerGlowScale * scale;
    const double time = elapsed + (layerPrewarm ? layerProfile.maxLife : 0);
    const auto last =
        static_cast<std::int64_t>(std::floor(time * layerProfile.emission));
    const auto first = std::max<std::int64_t>(
        0, static_cast<std::int64_t>(std::floor((time - layerProfile.maxLife) *
                                                layerProfile.emission)));
    particles_.clear();

    for (auto i = first; i <= last; ++i) {
      layerProfile.append(particles_,
                          static_cast<float>(time - static_cast<double>(i) /
                                                        layerProfile.emission),
                          static_cast<unsigned>(i + seedOffset), {0, 0}, {1, 1},
                          1);
    }

    for (auto &particle : particles_) {
      particle.origin = {emitter.x + particle.origin.x * scaleFactor,
                         emitter.y + particle.origin.y * scaleFactor};
      particle.size = {particle.size.x * scaleFactor,
                       particle.size.y * scaleFactor};
      if (opacity < 1) {
        particle.tint.a *= opacity;
      }
    }

    canvas.sprites(texture, particles_, layerBlend);
  };

  for (std::size_t index = 0; index < extraLayers.size(); ++index) {
    const auto &layer = extraLayers[index];
    if (layer.order < 0) {
      drawLayer(layer.texture.view(), layer.profile, layer.glowOffset,
                layer.glowScale, layer.prewarm, layer.blend,
                static_cast<unsigned>(17 + (index + 1) * 1009));
    }
  }

  drawLayer(glow.view(), profile, glowOffset, glowScale, prewarm, blend, 17);

  for (std::size_t index = 0; index < extraLayers.size(); ++index) {
    const auto &layer = extraLayers[index];
    if (layer.order >= 0) {
      drawLayer(layer.texture.view(), layer.profile, layer.glowOffset,
                layer.glowScale, layer.prewarm, layer.blend,
                static_cast<unsigned>(17 + (index + 1) * 1009));
    }
  }

  Image{image.view(), {1, 1, 1, opacity}}.draw(
      canvas, {box.x, center.y - size / 2, size, size});
}
} // namespace dnx::ui
