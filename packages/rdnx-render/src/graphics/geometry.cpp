#include "dnx/render/geometry.h"
#include <stdexcept>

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
  if (!valid())
    throw std::logic_error("Empty viewport");
  return {(p.x - bounds.x) * logical.width / bounds.w,
          (p.y - bounds.y) * logical.height / bounds.h};
}
Point Viewport::toPixels(Point p) const {
  if (!valid())
    throw std::logic_error("Empty viewport");
  return {bounds.x + p.x * bounds.w / logical.width,
          bounds.y + p.y * bounds.h / logical.height};
}
} // namespace dnx::render
