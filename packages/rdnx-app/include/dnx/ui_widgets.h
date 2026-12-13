#pragma once
#include "dnx/icons.h"
#include "dnx/text.h"
#include "dnx/ui.h"
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>
namespace dnx {
struct AppState;
} // namespace dnx
namespace dnx::ui {
struct JudgmentStyle {
  TextId label;
  ImU32 color;
};
inline constexpr std::array judgmentStyles{
    JudgmentStyle{TextId::JudgmentPerfect, ink::gold},
    JudgmentStyle{TextId::JudgmentGood, ink::success},
    JudgmentStyle{TextId::JudgmentMiss, ink::warning},
};
// Starts a page at the first content row. Pair with ImGui::End().
void beginTitledPage(const char *id, std::string_view title);
void buttonContent(ImDrawList &draw, ImVec2 p, ImVec2 dimensions,
                   const char *label, float fontSize, ImU32 color,
                   std::optional<Icon> type = std::nullopt);
bool actionButton(const char *id, const char *label, Icon icon,
                  ImVec2 dimensions, bool primary);
ImU32 difficultyColor(std::string_view name);
void selectionSurface(ImDrawList &draw, ImVec2 p, ImVec2 edge, ImU32 color,
                      bool selected, bool hovered);
void icon(ImDrawList &draw, Icon type, ImVec2 center, float radius,
          ImU32 color);
bool iconButton(const char *id, Icon type, ImVec2 dimensions);
enum class TextAlignment { Left, Right };
float drawGameModeSummary(ImDrawList &draw, const AppState &state, float edgeX,
                          float centerY, TextAlignment alignment);

} // namespace dnx::ui
