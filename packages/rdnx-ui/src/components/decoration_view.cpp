#include <algorithm>

#include <dnx/ui/decoration_view.h>

namespace dnx::ui {
namespace {
std::array<render::Vertex, 4> vertices(const render::TextureView &texture,
                                       const DecorationQuad *quad,
                                       render::Point anchor, float scale,
                                       float opacity) {
  const DecorationQuad centered{
      -texture.w / 2.f, -texture.h / 2.f, float(texture.w), 0, 0,
      float(texture.h)};
  auto vertex = [&](float u, float v) {
    const auto &[x, y, ux, uy, vx, vy] = quad ? *quad : centered;
    const float px = anchor.x + (x + ux * u + vx * v) * scale;
    const float py = anchor.y + (y + uy * u + vy * v) * scale;
    return render::Vertex{{px, py}, {1, 1, 1, opacity}, {u, v}};
  };
  return {vertex(0, 0), vertex(1, 0), vertex(1, 1), vertex(0, 1)};
}
} // namespace

void DecorationView::draw(render::Canvas &canvas, float opacity) const {
  if (opacity <= 0) {
    return;
  }

  constexpr float scale = DecorationMotion::displayScale;
  auto front = anchors.background;
  front[2] *= -1;
  struct Placement {
    const Part *part;
    std::array<float, 3> position;
  };
  std::array placements{
      Placement{&background, anchors.background}, Placement{&character, {}},
      Placement{&foreground, front}, Placement{&title, anchors.title}};

  // Preserve insertion order for equal depths without a per-frame allocation.
  for (std::size_t i = 1; i < placements.size(); ++i) {
    for (auto j = i;
         j && placements[j].position[2] > placements[j - 1].position[2]; --j) {
      std::swap(placements[j], placements[j - 1]);
    }
  }

  for (const auto &[part, position] : placements) {
    const Point anchor{origin.x + position[0] * scale,
                       origin.y + position[1] * scale};
    for (const auto &sprite : part->sprites) {
      const float alpha = sprite.opacity * part->opacity * opacity;
      if (alpha <= 0 || !sprite.image.valid()) {
        continue;
      }
      const auto *quad = sprite.transform ? &*sprite.transform : nullptr;
      canvas.quad(
          sprite.image, vertices(sprite.image, quad, anchor, scale, alpha),
          sprite.additive ? render::BlendMode::Add : render::BlendMode::Alpha);
    }
  }
}
} // namespace dnx::ui
