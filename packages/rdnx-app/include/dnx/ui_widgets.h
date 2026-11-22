#pragma once
#include "dnx/ui.h"
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
namespace dnx {
class Renderer;
enum class JudgeMode;
}
namespace dnx::ui {
enum class Icon {
  Settings,
  Close,
  Back,
  Forward,
  Retry,
  Replay,
  Play,
  Pause,
  Sort,
  Narrow,
  Mirror,
  Bleed,
  Accel,
  Auto,
  Background,
  ChevronUp,
  ChevronDown,
  Count
};
struct JudgmentStyle {
  const char *label;
  ImU32 color;
};
inline constexpr std::array judgmentStyles{
    JudgmentStyle{"PERFECT", IM_COL32(255, 221, 153, 255)},
    JudgmentStyle{"GOOD", IM_COL32(143, 237, 172, 255)},
    JudgmentStyle{"MISS", IM_COL32(255, 133, 150, 255)},
};
struct TextBounds {
  float left, top, right, bottom;
  float width() const { return right - left; }
  float height() const { return bottom - top; }
};
TextBounds textBounds(std::string_view text, float size,
                      ImFont *font = nullptr);
void buttonContent(ImDrawList &draw, ImVec2 p, ImVec2 dimensions,
                   const char *label, float fontSize, ImU32 color,
                   std::optional<Icon> type = std::nullopt);
std::array<float, 2> textPairY(std::string_view title, float titleSize,
                               std::string_view detail, float detailSize,
                               float height, float gap,
                               ImFont *font = nullptr);
bool actionButton(const char *id, const char *label, Icon icon,
                  ImVec2 dimensions, bool primary = false, float fontSize = 24);
ImU32 difficultyColor(std::string_view name);
void selectionSurface(ImDrawList &draw, ImVec2 p, ImVec2 edge, ImU32 color,
                      bool selected, bool hovered);
void loadIcons(Renderer &renderer);
void unloadIcons();
void icon(ImDrawList &draw, Icon type, ImVec2 center, float radius,
          ImU32 color);
bool iconButton(const char *id, Icon type, ImVec2 dimensions);
bool difficulty(const char *id, std::string_view name, int level, bool selected,
                ImVec2 dimensions);
bool optionButton(const char *id, const char *title, Icon type,
                  ImVec2 dimensions, const char *label, ImU32 accent);
inline constexpr ImU32 optionAccent = IM_COL32(158, 239, 233, 255);
inline constexpr ImU32 optionWarningAccent = IM_COL32(255, 130, 139, 255);
ImU32 judgeModeAccent(JudgeMode mode);

template <typename T> struct CycleOption {
  T value;
  const char *label;
  ImU32 accent = optionAccent;
};
template <typename T>
CycleOption(T, const char *, ImU32 = optionAccent) -> CycleOption<T>;

template <typename T, std::size_t N>
bool cycleOption(const char *id, const char *title, Icon iconType,
                 ImVec2 dimensions, T &value,
                 const std::array<CycleOption<T>, N> &choices) {
  static_assert(N > 0);
  auto choice = std::ranges::find(choices, value, &CycleOption<T>::value);
  if (choice == choices.end()) {
    choice = choices.begin();
  }
  if (!optionButton(id, title, iconType, dimensions, choice->label,
                    choice == choices.begin() ? 0 : choice->accent)) {
    return false;
  }
  ++choice;
  value = (choice == choices.end() ? choices.front() : *choice).value;
  return true;
}

bool playButton(ImVec2 dimensions);
} // namespace dnx::ui
