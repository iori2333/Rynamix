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

ImU32 judgeModeAccent(JudgeMode mode) {
  switch (mode) {
  case JudgeMode::Fixed:
    return ink::accent;
  case JudgeMode::Strict:
    return ink::warning;
  default:
    return 0;
  }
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
namespace {
void text(ImDrawList &draw, ImVec2 pos, float fontSize, ImU32 color,
          const char *value, ImFont *font = ImGui::GetFont()) {
  draw.AddText(font, unit(fontSize), pos, color, value);
}
} // namespace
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
bool difficulty(const char *id, std::string_view name, int level, bool selected,
                ImVec2 dimensions, Texts tr) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool available = level >= 0;
  ImGui::BeginDisabled(!available);
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  const bool hovered = ImGui::IsItemHovered();
  ImGui::EndDisabled();
  auto &draw = *ImGui::GetWindowDrawList();
  auto color = difficultyColor(name);
  const auto edge = ImVec2{p.x + dimensions.x, p.y + dimensions.y};
  selectionSurface(draw, p, edge, color, selected, hovered);
  draw.AddRectFilled({p.x + unit(18), p.y + unit(18)},
                     {p.x + unit(45), p.y + unit(21)},
                     available ? color : withAlpha(ink::disabled, 80));
  const auto label = difficultyDisplayName(name, tr);
  draw.AddText(titleFont, unit(type::small), {p.x + unit(18), p.y + unit(33)},
               available ? color : withAlpha(ink::disabled, 140),
               label.c_str());
  const auto number = available ? std::format("{:02}", level) : "—";
  text(draw, {p.x + unit(18), p.y + unit(60)}, type::title,
       available ? ink::primary : withAlpha(ink::disabled, 100), number.c_str(),
       titleFont);
  if (selected) {
    draw.AddTriangleFilled({edge.x - unit(22.5f), p.y + unit(12)},
                           {edge.x - unit(12), p.y + unit(12)},
                           {edge.x - unit(12), p.y + unit(22.5f)}, color);
  }
  return clicked;
}
bool optionButton(const char *id, const char *title, Icon type,
                  ImVec2 dimensions, const char *label, ImU32 accent) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 edge{p.x + dimensions.x, p.y + dimensions.y};
  auto fill = surface::option;
  if (accent) {
    const auto tint = ImGui::ColorConvertU32ToFloat4(accent);
    fill = ImGui::ColorConvertFloat4ToU32(
        {tint.x * .4f, tint.y * .4f, tint.z * .4f, .6f});
  }
  draw.AddRectFilled(p, edge, fill, unit(6));
  if (ImGui::IsItemHovered()) {
    const auto hover = accent ? withAlpha(accent, 32) : surface::optionHover;
    draw.AddRectFilled(p, edge, hover, unit(6));
  }
  const auto color = accent ? accent : ink::muted;
  icon(draw, type, {p.x + unit(36), p.y + dimensions.y / 2}, unit(15), color);
  const auto y = textPairY(textBounds(title, type::caption).line(),
                           textBounds(label, type::small).line(),
                           dimensions.y / (2 * unit(1)), TextSpacing::Compact);
  text(draw, {p.x + unit(66), p.y + unit(y[0])}, type::caption, color, title);
  text(draw, {p.x + unit(66), p.y + unit(y[1])}, type::small,
       accent ? ink::primary : ink::muted, label);
  return clicked;
}
bool playButton(ImVec2 dimensions, const char *label, bool available) {
  const auto p = ImGui::GetCursorScreenPos();
  ImGui::BeginDisabled(!available);
  const bool clicked = ImGui::InvisibleButton("##play", dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 edge{p.x + dimensions.x, p.y + dimensions.y};
  const auto fill = !available               ? surface::playDisabled
                    : ImGui::IsItemHovered() ? withAlpha(surface::play, 245)
                                             : surface::play;
  draw.AddRectFilled(p, edge, fill, unit(6));
  buttonContent(draw, p, dimensions, label, type::heading,
                available ? ink::onLight : ink::muted, Icon::Play);
  ImGui::EndDisabled();
  return clicked;
}
} // namespace dnx::ui
