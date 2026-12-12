#pragma once
#include "dnx/ui.h"
#include <array>
#include <span>
#include <string_view>

namespace dnx::ui {
struct TextBounds {
  float left = 0, top = 0, right = 0, bottom = 0;
  float baseline = 0;
  float width() const { return right - left; }
  float height() const { return bottom - top; }
  float heightAboveBaseline() const { return std::max(0.f, baseline - top); }
  float centeredY(float center) const {
    return center + heightAboveBaseline() * .5f - baseline;
  }
};

TextBounds textBounds(std::string_view text, float size, ImFont *font = nullptr);
std::array<float, 2> textPairY(std::string_view first, float firstSize,
                               std::string_view second, float secondSize,
                               float center, float gap,
                               ImFont *firstFont = nullptr,
                               ImFont *secondFont = nullptr);

// Resolve the face at draw time so a theme change cannot leave stale fonts.
struct TextStyle {
  enum class Face { Text, Title };
  float size;
  ImU32 color = ink::primary;
  Face face = Face::Text;

  ImFont *font() const {
    return face == Face::Title ? titleFont : ImGui::GetIO().FontDefault;
  }
  TextBounds bounds(std::string_view text) const {
    return textBounds(text, size, font());
  }
  TextStyle fit(std::string_view value, float width) const;
  void draw(ImDrawList &list, float x, float y, std::string_view value) const;
};

struct TextLabel {
  std::string_view text;
  ImU32 color = 0;
  TextBounds bounds{};
};

class SeparatedTextLine {
public:
  SeparatedTextLine(std::span<TextLabel> labels, float size, ImFont *font);
  float width() const { return width_; }
  float height() const { return height_; }
  void draw(ImDrawList &draw, float left, float center,
            ImU32 separatorColor) const;

private:
  std::span<TextLabel> labels_;
  float size_;
  ImFont *font_;
  TextBounds separator_;
  float width_ = 0;
  float height_ = 0;
};
} // namespace dnx::ui
