#pragma once

#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

#include <dnx/render/geometry.h>

namespace dnx::render {
namespace detail {
struct FontFace;
struct TextEngine;
} // namespace detail

class Font;

class FontView {
public:
  Font resized(float size) const;
  // Relative to the line origin used by Canvas::text. Overhangs can have
  // negative y without changing the baseline of adjacent runs.
  Rect inkBounds(std::string_view text) const;
  bool valid() const { return !face_.expired(); }

private:
  friend class Font;
  friend class Canvas;
  std::weak_ptr<detail::FontFace> face_;
};

class Font {
public:
  // The shared bytes must stay immutable while a face references them.
  static Font load(std::shared_ptr<const std::vector<std::uint8_t>> data,
                   float size, FontView fallback = {});

  FontView view() const {
    FontView result;
    result.face_ = face_;
    return result;
  }

private:
  friend class FontView;
  std::shared_ptr<detail::FontFace> face_;
};

// Single-line UTF-8 text, measured and drawn with the same font.
struct TextRun {
  std::string_view text;
  FontView font;
  Color color{};
};

struct TextMetrics {
  float width = 0, height = 0, baseline = 0;
  // Single-line box and distance between consecutive baselines.
  float lineHeight = height;
  float lineAdvance = lineHeight;
};
} // namespace dnx::render
