#include <dnx/ui/grade_badge.h>

namespace dnx::ui {
render::TextureView GradeBadge::icon() const {
  for (const auto &layer : composition.layers) {
    if (layer.type == render::AnimationComposition::Layer::Type::Sprite &&
        layer.texture.valid()) {
      return layer.texture;
    }
  }
  return {};
}

render::Color GradeBadge::textColor() const {
  return composition.meta.textColor.value_or(render::Color{1, 1, 1, 1});
}

void GradeBadge::draw(render::Canvas &canvas, render::Rect box, double elapsed,
                      float opacity) const {
  if (opacity <= 0 || composition.layers.empty()) {
    return;
  }
  const float size = box.w;
  const render::Point center{box.x + size / 2, box.y + box.h / 2};
  const float ref =
      composition.referenceSize > 0 ? composition.referenceSize : 540.f;
  const float scale = size / ref;
  renderer_.draw(canvas, composition,
                 render::AnimationContext::at(elapsed)
                     .atOrigin(center)
                     .withScale(scale)
                     .withOpacity(opacity)
                     .withSeed(17));
}
} // namespace dnx::ui
