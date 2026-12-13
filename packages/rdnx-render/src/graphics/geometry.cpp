#include <cmath>
#include <stdexcept>

#include <dnx/render/geometry.h>

namespace dnx::render {
bool Viewport::valid() const {
  return logical.width > 0 && logical.height > 0 && bounds.w > 0 &&
         bounds.h > 0;
}

bool Viewport::contains(Point p) const {
  return valid() && p.x >= bounds.x && p.y >= bounds.y &&
         p.x < bounds.x + bounds.w && p.y < bounds.y + bounds.h;
}

Point Viewport::toLogical(Point p) const {
  if (!valid()) {
    throw std::logic_error("Empty viewport");
  }
  return {(p.x - bounds.x) * logical.width / bounds.w,
          (p.y - bounds.y) * logical.height / bounds.h};
}

Point Viewport::toPixels(Point p) const {
  if (!valid()) {
    throw std::logic_error("Empty viewport");
  }
  return {bounds.x + p.x * bounds.w / logical.width,
          bounds.y + p.y * bounds.h / logical.height};
}

Rect Viewport::pixelBounds(Rect rect) const {
  const auto a = toPixels({rect.x, rect.y});
  const auto b = toPixels({rect.x + rect.w, rect.y + rect.h});
  // SDL rasterizes the presentation origin at floor(offset). Pin the
  // outer edges to that image, rounding shared interior edges normally.
  const auto edge = [](float p, float origin, float size) {
    if (p == origin) {
      return std::floor(origin);
    }
    if (p == origin + size) {
      return std::floor(origin) + std::round(size);
    }
    return std::round(p);
  };
  const float x = edge(a.x, bounds.x, bounds.w),
              y = edge(a.y, bounds.y, bounds.h);
  return {x, y, edge(b.x, bounds.x, bounds.w) - x,
          edge(b.y, bounds.y, bounds.h) - y};
}
} // namespace dnx::render
