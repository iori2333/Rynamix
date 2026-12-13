#pragma once

#include <dnx/render/color.h>

namespace dnx::render {
struct Point {
  float x = 0, y = 0;
};

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
};

struct Size {
  int width, height;
};

struct Vertex {
  Point position;
  Color color;
  Point uv;
};

// Use the actual presentation bounds, including fractional letterbox offsets.
// Input coordinates are output pixels, before converting to the logical space.
struct Viewport {
  Size logical;
  Rect bounds;
  bool valid() const;
  bool contains(Point pixel) const;
  Point toLogical(Point pixel) const;
  Point toPixels(Point logicalPoint) const;
  // Round shared edges in output pixels, including letterbox offsets.
  Rect pixelBounds(Rect logicalRect) const;
};
} // namespace dnx::render
