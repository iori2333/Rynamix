#pragma once
#include <algorithm>
#include <imgui.h>
namespace dnx::ui {
// Design units. Apply the display scale only when drawing.
namespace type {
inline constexpr float small = 18, caption = 24, body = 30, heading = 36,
                       title = 48, display = 60, score = 120;
}
namespace ink {
inline constexpr ImU32 primary = IM_COL32(237, 247, 251, 255);
inline constexpr ImU32 muted = IM_COL32(151, 178, 192, 255);
inline constexpr ImU32 disabled = IM_COL32(112, 138, 156, 255);
inline constexpr ImU32 accent = IM_COL32(149, 237, 239, 255);
inline constexpr ImU32 gold = IM_COL32(255, 221, 153, 255);
inline constexpr ImU32 success = IM_COL32(143, 237, 172, 255);
inline constexpr ImU32 warning = IM_COL32(255, 133, 150, 255);
inline constexpr ImU32 onLight = IM_COL32(6, 42, 53, 255);
} // namespace ink

constexpr ImU32 withAlpha(ImU32 color, unsigned alpha) {
  return (color & ~IM_COL32_A_MASK) | IM_COL32(0, 0, 0, alpha);
}

namespace surface {
inline constexpr ImU32 card = IM_COL32(7, 14, 24, 155);
inline constexpr ImU32 option = IM_COL32(9, 17, 28, 165);
inline constexpr ImU32 iconHover = IM_COL32(174, 226, 239, 25);
inline constexpr ImU32 optionHover = IM_COL32(208, 224, 235, 32);
inline constexpr ImU32 primaryAction = IM_COL32(105, 222, 230, 32);
inline constexpr ImU32 play = IM_COL32(109, 209, 216, 220);
inline constexpr ImU32 playDisabled = IM_COL32(72, 90, 103, 190);
inline constexpr ImU32 resultPanel = IM_COL32(7, 16, 27, 145);
inline constexpr ImU32 previewPanel = IM_COL32(13, 23, 34, 128);
inline constexpr ImU32 divider = IM_COL32(204, 235, 247, 45);
inline constexpr ImU32 subtleDivider = withAlpha(divider, 35);
inline constexpr ImVec4 searchHovered{.08f, .18f, .21f, .75f};
inline constexpr ImVec4 searchActive{.10f, .24f, .27f, .85f};
inline constexpr ImVec4 searchBorder{.57f, .93f, .92f, .25f};
} // namespace surface

inline float unit(float value) {
  return value * ImGui::GetStyle().FontScaleMain *
         ImGui::GetStyle().FontScaleDpi;
}
inline ImFont *titleFont = nullptr;
inline ImVec2 canvasOrigin;
inline ImVec2 canvasSize;
inline float touchScale = 0;
inline float target(float designSize) {
  return std::max(unit(designSize), 48 * touchScale);
}
inline ImVec2 size(float x, float y) { return {unit(x), unit(y)}; }
inline ImVec2 position(float x, float y) {
  return {canvasOrigin.x + unit(x), canvasOrigin.y + unit(y)};
}
inline constexpr ImVec4 controlAccent{.37f, .89f, .94f, 1};
inline constexpr auto pageFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings;
inline void heading(const char *eyebrow, const char *title) {
  ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ink::accent), "%s",
                     eyebrow);
  ImGui::PushFont(nullptr, type::title);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  ImGui::Dummy(size(0, 12));
}
bool choice(const char *id, const char *label, bool selected,
            ImVec2 dimensions);
} // namespace dnx::ui
