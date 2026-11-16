#pragma once
#include "dnx/ui.h"
#include <array>
#include <string_view>
namespace dnx::ui {
enum class Icon {
  Settings,
  Close,
  Back,
  Forward,
  Retry,
  Play,
  Sort,
  Narrow,
  Mirror,
  Bleed,
  Auto
};
struct TextBounds {
  float left, top, right, bottom;
  float width() const { return right - left; }
  float height() const { return bottom - top; }
};
TextBounds textBounds(std::string_view text, float size,
                      ImFont *font = nullptr);
std::array<float, 2> textPairY(std::string_view title, float titleSize,
                               std::string_view detail, float detailSize,
                               float height, float gap);
bool actionButton(const char *id, const char *label, Icon icon,
                  ImVec2 dimensions, bool primary = false, float fontSize = 24);
ImU32 difficultyColor(std::string_view name);
void selectionSurface(ImDrawList &draw, ImVec2 p, ImVec2 edge, ImU32 color,
                      bool selected, bool hovered);
void icon(ImDrawList &draw, Icon type, ImVec2 center, float radius,
          ImU32 color);
bool iconButton(const char *id, Icon type, ImVec2 dimensions);
bool difficulty(const char *id, std::string_view name, int level, bool selected,
                ImVec2 dimensions);
bool mode(const char *id, const char *title, Icon type, bool enabled,
          bool fixed, ImVec2 dimensions, const char *detail = nullptr);
bool playButton(ImVec2 dimensions);
} // namespace dnx::ui
