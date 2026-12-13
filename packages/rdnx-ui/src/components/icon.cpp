#include <bit>
#include <cmath>
#include <stdexcept>

#include <dnx/render/image.h>
#include <dnx/ui/icon.h>
#include <dnx/ui/image.h>

namespace dnx::ui {
namespace {
int iconPixels(float side, render::Viewport viewport) {
  const float pixels = side * viewport.bounds.w / viewport.logical.width;
  if (!(pixels > 0 && pixels <= 16384)) {
    throw std::invalid_argument("Invalid icon size");
  }
  return std::bit_ceil(static_cast<unsigned>(std::ceil(pixels)));
}
} // namespace

void IconCache::warm(render::Viewport viewport, float side) {
  if (raster_.valid()) {
    if (!raster_.ready()) {
      return;
    }
    auto &source = sources_[next_ - 1];
    auto image = raster_.get();
    if (!source.sizes.contains(pendingSize_)) {
      source.sizes.emplace(pendingSize_, device_.upload(image));
    }
  }

  while (next_ < sources_.size()) {
    const auto id = static_cast<IconId>(next_);
    const auto &source = sources_[next_++];
    if (source.svg.empty()) {
      continue;
    }
    const bool small = id >= IconId::Narrow && id <= IconId::ChevronDown;
    pendingSize_ = iconPixels(small ? 30 : side, viewport);
    if (!source.sizes.contains(pendingSize_)) {
      raster_.start([svg = source.svg, size = pendingSize_] {
        return render::Image::svg(svg, {size, size});
      });
      return;
    }
  }
}

void IconCache::invalidate() {
  raster_.cancel();
  next_ = 0;
  for (auto &source : sources_) {
    source.sizes.clear();
  }
}

void IconCache::set(IconId id, std::vector<std::uint8_t> svg) {
  raster_.cancel();
  next_ = 0;
  sources_.at(static_cast<std::size_t>(id)) = {std::move(svg), {}};
}

const render::Texture &IconCache::get(IconId id, float side,
                                      render::Viewport viewport) {
  auto &source = sources_.at(static_cast<std::size_t>(id));
  const int size = iconPixels(side, viewport);
  if (auto it = source.sizes.find(size); it != source.sizes.end()) {
    return it->second;
  }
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
  if (!icons || id == IconId::None || box.w <= 0 || box.h <= 0) {
    return;
  }
  const auto &texture =
      icons->get(id, std::min(box.w, box.h), canvas.viewport());
  Image{texture.view(), tint}.draw(canvas, box, Image::Fit::Contain);
}
} // namespace dnx::ui
