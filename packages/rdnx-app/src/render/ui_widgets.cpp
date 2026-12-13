#include "dnx/ui_widgets.h"
#include "dnx/app_state.h"
#include "dnx/game/model.h"
#include "dnx/gameplay_hud.h"
#include "dnx/ui_text.h"
#include <algorithm>
#include <array>
#include <format>
#include <optional>
namespace dnx::ui {
void beginTitledPage(const char *id, std::string_view title) {
  setNextPageWindow();
  ImGui::SetNextWindowScroll({0, 0});
  ImGui::Begin(id, nullptr,
               pageFlags | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);

  auto &draw = *ImGui::GetWindowDrawList();
  constexpr TextStyle style{type::title};
  const auto bounds = style.bounds(title);
  style.draw(draw, page::left - bounds.left, page::top - bounds.top, title);
  draw.AddLine(position(page::left, page::dividerY),
               position(page::right, page::dividerY), surface::divider);
  ImGui::SetCursorPosY(unit(page::bodyY - page::top));
}

float drawGameModeSummary(ImDrawList &draw, const AppState &state, float edgeX,
                          float centerY, TextAlignment alignment) {
  constexpr float fontSize = type::caption;
  const auto modes = gameModeSummary(state);
  const auto label = [](const HudLabel &item) {
    const auto c = item.color;
    return TextLabel{item.text,
                     ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, c.a})};
  };
  std::array statusLabels{label(modes.status)};
  std::array<TextLabel, 4> optionLabels;
  std::ranges::transform(modes.options, optionLabels.begin(), label);
  const SeparatedTextLine statusLine(statusLabels, fontSize, titleFont);
  const SeparatedTextLine optionLine(optionLabels, fontSize, titleFont);
  const auto [statusTop, optionTop] =
      textPairY({0, statusLine.height()}, {0, optionLine.height()}, centerY);
  const auto left = [&](const SeparatedTextLine &line) {
    return alignment == TextAlignment::Right ? edgeX - line.width() : edgeX;
  };
  statusLine.draw(draw, left(statusLine), statusTop, ink::muted);
  optionLine.draw(draw, left(optionLine), optionTop, ink::muted);
  return std::max(statusLine.width(), optionLine.width());
}
void buttonContent(ImDrawList &draw, ImVec2 p, ImVec2 dimensions,
                   const char *label, float fontSize, ImU32 color,
                   std::optional<Icon> type) {
  const auto bounds = textBounds(label, fontSize);
  const float iconSpace = type ? 54.f : 0.f;
  const float left = (dimensions.x - unit(bounds.width() + iconSpace)) / 2;
  if (type) {
    icon(draw, *type, {p.x + left + unit(15), p.y + dimensions.y / 2}, unit(15),
         color);
  }
  draw.AddText(ImGui::GetFont(), unit(fontSize),
               {p.x + left + unit(iconSpace - bounds.left),
                p.y + dimensions.y / 2 + unit(bounds.centeredY(0))},
               color, label);
}
bool actionButton(const char *id, const char *label, Icon type,
                  ImVec2 dimensions, bool primary) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  const auto edge = ImVec2{p.x + dimensions.x, p.y + dimensions.y};
  using ink::accent;
  selectionSurface(draw, p, edge, accent, primary, ImGui::IsItemHovered());
  if (primary) {
    draw.AddRectFilled(p, edge, surface::primaryAction, unit(6));
  }
  buttonContent(draw, p, dimensions, label, type::body,
                primary ? accent : ink::primary, type);
  return clicked;
}
ImU32 difficultyColor(std::string_view name) {
  const auto c = difficultyTint(name);
  return ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, c.a});
}
void selectionSurface(ImDrawList &draw, ImVec2 p, ImVec2 edge, ImU32 color,
                      bool selected, bool hovered) {
  draw.AddRectFilled(p, edge,
                     selected ? withAlpha(surface::card, 215) : surface::card,
                     unit(6));
  draw.AddRectFilled(p, edge,
                     withAlpha(color, selected  ? 46
                                      : hovered ? 30
                                                : 12),
                     unit(6));
  if (selected) {
    draw.AddRect(p, edge, color, unit(6), 0, unit(2.25f));
  }
}
bool iconButton(const char *id, Icon type, ImVec2 dimensions) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  if (ImGui::IsItemHovered()) {
    draw.AddRectFilled(p, {p.x + dimensions.x, p.y + dimensions.y},
                       surface::iconHover, unit(9));
  }
  icon(draw, type, {p.x + dimensions.x / 2, p.y + dimensions.y / 2},
       unit(19.5f), ink::primary);
  return clicked;
}
} // namespace dnx::ui
