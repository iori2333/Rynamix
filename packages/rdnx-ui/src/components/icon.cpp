#include "dnx/ui/icon.h"
#include "dnx/render/image.h"
#include "dnx/ui/image.h"
#include <bit>
#include <cmath>
#include <stdexcept>

namespace dnx::ui {
void IconCache::invalidate() {
  for (auto &source : sources_)
    source.sizes.clear();
}
void IconCache::set(IconId id, std::vector<std::uint8_t> svg) {
  sources_.at(static_cast<std::size_t>(id)) = {std::move(svg), {}};
}
const render::Texture &IconCache::get(IconId id, float side,
                                      render::Viewport viewport) {
  auto &source = sources_.at(static_cast<std::size_t>(id));
  const float pixels = side * viewport.bounds.w / viewport.logical.width;
  if (!(pixels > 0 && pixels <= 16384))
    throw std::invalid_argument("Invalid icon size");
  const int size = std::bit_ceil(static_cast<unsigned>(std::ceil(pixels)));
  if (auto it = source.sizes.find(size); it != source.sizes.end())
    return it->second;
  auto texture = device_.upload(render::Image::svg(source.svg, {size, size}));
  return source.sizes.emplace(size, std::move(texture)).first->second;
}

void Icon::setIcon(IconId id) {
  if (id_ != id) {
    id_ = id;
    invalidatePaint();
  }
}
void Icon::setSize(float size) {
  if (size_ != size) {
    size_ = size;
    invalidate();
  }
}
void Icon::setTint(render::Color tint) {
  if (tint_ != tint) {
    tint_ = tint;
    invalidatePaint();
  }
}
SizeHint Icon::onMeasure(const Layout &, Extent) {
  return {{size_, size_}, {size_, size_}};
}
void Icon::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const float side = std::min({size_, b.w, b.h});
  draw(canvas, style, id_,
       {b.x + (b.w - side) / 2, b.y + (b.h - side) / 2, side, side}, tint_);
}
void Icon::draw(render::Canvas &canvas, const Style &style, IconId id, Rect box,
                render::Color tint) {
  const auto icons = style.icons.lock();
  if (!icons || id == IconId::None || box.w <= 0 || box.h <= 0)
    return;
  const auto &texture =
      icons->get(id, std::min(box.w, box.h), canvas.viewport());
  Image{texture.view(), tint}.draw(canvas, box, Image::Fit::Contain);
}
} // namespace dnx::ui
