#pragma once

namespace dnx::render {
// RGB multipliers may exceed 1 for highlights. Alpha is in [0, 1].
struct Color {
  float r = 1, g = 1, b = 1, a = 1;
  bool operator==(const Color &) const = default;
};

enum class BlendMode { Alpha, Add, Premultiplied };
} // namespace dnx::render
