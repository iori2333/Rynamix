#include <algorithm>

#include <dnx/ui/image.h>

namespace dnx::ui {
void Image::draw(render::Canvas &canvas, render::Rect box, Fit fit) const {
  if (!texture.valid() || tint.a <= 0 || box.w <= 0 || box.h <= 0) {
    return;
  }
  const render::Rect source{0, 0, float(texture.w), float(texture.h)};
  if (fit != Fit::Stretch) {
    float scale = box.w / source.w;
    if (fit == Fit::Contain) {
      scale = std::min(scale, box.h / source.h);
    }
    const float width = source.w * scale;
    const float height = source.h * scale;
    box = {box.x + (box.w - width) / 2, box.y + (box.h - height) / 2, width,
           height};
  }
  canvas.image(texture, source, box, tint);
}
} // namespace dnx::ui
