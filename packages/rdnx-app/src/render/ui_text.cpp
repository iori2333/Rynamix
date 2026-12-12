#include "dnx/ui_text.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cfloat>

namespace dnx::ui {
namespace {
constexpr float separatorGap = 9;
constexpr std::string_view separator = "/";
}

TextBounds textBounds(std::string_view text, float size, ImFont *font) {
  if (text.empty()) {
    return {};
  }
  ImGui::PushFont(font ? font : ImGui::GetFont(), size);
  auto &baked = *ImGui::GetFontBaked();
  TextBounds bounds{FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX, baked.Ascent};
  const char *cursor = text.data();
  const char *end = cursor + text.size();
  float x = 0;
  while (cursor < end) {
    const auto &glyph = *baked.FindGlyph(SDL_StepUTF8(&cursor, nullptr));
    if (glyph.Visible) {
      bounds.left = std::min(bounds.left, x + glyph.X0);
      bounds.right = std::max(bounds.right, x + glyph.X1);
      bounds.top = std::min(bounds.top, glyph.Y0);
      bounds.bottom = std::max(bounds.bottom, glyph.Y1);
    }
    x += glyph.AdvanceX;
  }
  ImGui::PopFont();
  if (bounds.left == FLT_MAX) {
    return {};
  }
  const float scale = unit(1);
  return {bounds.left / scale, bounds.top / scale, bounds.right / scale,
          bounds.bottom / scale, bounds.baseline / scale};
}

std::array<float, 2> textPairY(std::string_view first, float firstSize,
                               std::string_view second, float secondSize,
                               float center, float gap, ImFont *firstFont,
                               ImFont *secondFont) {
  const auto a = textBounds(first, firstSize, firstFont);
  const auto b = textBounds(second, secondSize, secondFont);
  const float firstHeight = a.heightAboveBaseline();
  const float top = center - (firstHeight + gap + b.heightAboveBaseline()) / 2;
  return {top - a.top, top + firstHeight + gap - b.top};
}

TextStyle TextStyle::fit(std::string_view value, float width) const {
  if (value.empty())
    return *this;
  const float advance =
      font()
          ->CalcTextSizeA(unit(size), FLT_MAX, 0, value.data(),
                          value.data() + value.size())
          .x;
  auto result = *this;
  if (advance > 0)
    result.size *= std::clamp(unit(width) / advance, 0.f, 1.f);
  return result;
}

void TextStyle::draw(ImDrawList &list, float x, float y,
                     std::string_view value) const {
  if (!value.empty() && size > 0)
    list.AddText(font(), unit(size), position(x, y), color, value.data(),
                 value.data() + value.size());
}

SeparatedTextLine::SeparatedTextLine(std::span<TextLabel> labels, float size,
                                     ImFont *font)
    : labels_(labels), size_(size), font_(font ? font : ImGui::GetFont()) {
  int count = 0;
  for (auto &label : labels_) {
    if (label.text.empty()) {
      continue;
    }
    label.bounds = textBounds(label.text, size_, font_);
    width_ += label.bounds.width();
    height_ = std::max(height_, label.bounds.heightAboveBaseline());
    ++count;
  }
  if (count > 1) {
    separator_ = textBounds(separator, size_, font_);
    width_ += (count - 1) * (separator_.width() + 2 * separatorGap);
    height_ = std::max(height_, separator_.heightAboveBaseline());
  }
}

void SeparatedTextLine::draw(ImDrawList &draw, float left, float center,
                             ImU32 separatorColor) const {
  const float baseline = center + height_ * .5f;
  const auto render = [&](std::string_view text, const TextBounds &bounds,
                           ImU32 color) {
    draw.AddText(font_, unit(size_),
                 position(left - bounds.left, baseline - bounds.baseline),
                 color, text.data(), text.data() + text.size());
    left += bounds.width();
  };
  bool hasLabel = false;
  for (const auto &label : labels_) {
    if (label.text.empty()) {
      continue;
    }
    if (hasLabel) {
      left += separatorGap;
      render(separator, separator_, separatorColor);
      left += separatorGap;
    }
    render(label.text, label.bounds, label.color);
    hasLabel = true;
  }
}
} // namespace dnx::ui
