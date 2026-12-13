#pragma once

namespace dnx {
struct Point {
  float x, y;
};

namespace canvas {
inline constexpr int width = 1920, height = 1080;
inline constexpr float centerX = width / 2.f, centerY = height / 2.f;

constexpr bool contains(float x, float y) {
  return x >= 0 && x < width && y >= 0 && y < height;
}

constexpr float mirrorX(float x) { return width - x; }
} // namespace canvas
} // namespace dnx
