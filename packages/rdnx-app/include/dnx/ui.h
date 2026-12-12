#pragma once
#include <algorithm>
#include <imgui.h>
namespace dnx::ui {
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
inline constexpr ImVec4 accent{.37f, .89f, .94f, 1};
inline constexpr auto pageFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings;
inline void heading(const char *eyebrow, const char *title) {
  ImGui::TextColored(accent, "%s", eyebrow);
  ImGui::PushFont(nullptr, 48);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  ImGui::Dummy(size(0, 12));
}
bool choice(const char *id, const char *label, bool selected,
            ImVec2 dimensions);
} // namespace dnx::ui
