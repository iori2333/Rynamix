#pragma once
#include <algorithm>
#include <array>

namespace dnx::ui {
// Both offsets are relative to the drawing origin. Descenders can occupy
// the space below the baseline without pushing the next line down.
struct TextLine {
  float top = 0, baseline = 0;
  constexpr float heightAboveBaseline() const {
    return std::max(0.f, baseline - top);
  }
  constexpr float centeredY(float center) const {
    return center + heightAboveBaseline() / 2 - baseline;
  }
};

enum class TextSpacing { Regular, Compact };

// Returns the drawing origins, in logical units, for a centered pair.
constexpr std::array<float, 2>
textPairY(TextLine first, TextLine second, float center,
          TextSpacing spacing = TextSpacing::Regular) {
  const float a = first.heightAboveBaseline(), b = second.heightAboveBaseline();
  const float gap =
      a > 0 && b > 0 ? (spacing == TextSpacing::Compact ? 12.f : 16.f) : 0.f;
  return {first.centeredY(center - (b + gap) / 2),
          second.centeredY(center + (a + gap) / 2)};
}
} // namespace dnx::ui
