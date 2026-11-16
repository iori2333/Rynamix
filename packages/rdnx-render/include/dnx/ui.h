#pragma once
#include <imgui.h>
namespace dnx::ui {
inline float unit(float value) {
  return value * ImGui::GetStyle().FontScaleMain *
         ImGui::GetStyle().FontScaleDpi;
}
inline ImFont *titleFont = nullptr;
inline ImVec2 safeOrigin;
inline ImVec2 safeSize;
inline ImVec2 size(float x, float y) { return {unit(x), unit(y)}; }
inline ImVec2 position(float x, float y) {
  return {safeOrigin.x + unit(x), safeOrigin.y + unit(y)};
}
inline void touchScroll() {
  const auto &io = ImGui::GetIO();
  if (io.MouseSource == ImGuiMouseSource_TouchScreen &&
      ImGui::IsWindowHovered() && !ImGui::IsAnyItemActive() &&
      ImGui::IsMouseDragging(0, unit(6))) {
    ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
  }
}
inline constexpr ImVec4 accent{.37f, .89f, .94f, 1};
inline constexpr auto pageFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoSavedSettings;
inline void heading(const char *eyebrow, const char *title) {
  ImGui::TextColored(accent, "%s", eyebrow);
  ImGui::PushFont(nullptr, 32);
  ImGui::TextUnformatted(title);
  ImGui::PopFont();
  ImGui::Dummy(size(0, 8));
}
bool choice(const char *label, bool selected, ImVec2 dimensions);
} // namespace dnx::ui
