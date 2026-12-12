#include "dnx/ui_widgets.h"
#include "dnx/app_state.h"
#include "dnx/game/model.h"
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
  using ink::gold;
  using ink::muted;
  constexpr float fontSize = type::caption;
  constexpr float rowGap = 12;
  const auto &options = state.gameOptions();
  const auto tr = state.settings.texts();
  const char *status = "";
  if (state.tutorial) {
    status = tr(TextId::ModeTutorial);
  } else if (state.replay) {
    status = tr(TextId::ModeReplay);
  } else {
    switch (options.autoplay.mode) {
    case AutoMode::Off:
      break;
    case AutoMode::LeftAuto:
      status = tr(TextId::ModeLeftAuto);
      break;
    case AutoMode::RightAuto:
      status = tr(TextId::ModeRightAuto);
      break;
    case AutoMode::LeftRightAuto:
      status = tr(TextId::ModeLeftRightAuto);
      break;
    case AutoMode::FullAuto:
      status = tr(TextId::ModeFullAuto);
      break;
    }
  }
  std::array statusLabels{TextLabel{status, state.tutorial ? muted : gold}};
  const auto narrow =
      !state.tutorial && options.narrow != NarrowMode::Off
          ? tr.format(TextId::ModeNarrow, tr(narrowText(options.narrow)))
          : std::string{};
  const auto judgeMode =
      state.tutorial ? JudgeMode::Default : options.judgeMode;
  const char *judgeLabel =
      judgeMode == JudgeMode::Default ? "" : tr(judgeModeText(judgeMode));
  std::array optionLabels{
      TextLabel{!state.tutorial && options.mirror ? tr(TextId::OptionMirror)
                                                  : "",
                muted},
      TextLabel{narrow, muted},
      TextLabel{!state.tutorial && options.bleed ? tr(TextId::OptionBleed) : "",
                ink::warning},
      TextLabel{judgeLabel, judgeModeAccent(judgeMode)},
  };
  const SeparatedTextLine statusLine(statusLabels, fontSize, titleFont);
  const SeparatedTextLine optionLine(optionLabels, fontSize, titleFont);
  const float gap =
      statusLine.height() > 0 && optionLine.height() > 0 ? rowGap : 0;
  const auto left = [&](const SeparatedTextLine &line) {
    return alignment == TextAlignment::Right ? edgeX - line.width() : edgeX;
  };
  statusLine.draw(draw, left(statusLine),
                  centerY - (optionLine.height() + gap) / 2, muted);
  optionLine.draw(draw, left(optionLine),
                  centerY + (statusLine.height() + gap) / 2, muted);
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
bool choice(const char *id, const char *label, bool selected,
            ImVec2 dimensions) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  selectionSurface(draw, p, {p.x + dimensions.x, p.y + dimensions.y},
                   ink::accent, selected, ImGui::IsItemHovered());
  buttonContent(draw, p, dimensions, label, type::body, ink::primary,
                std::nullopt);
  return clicked;
}
ImU32 difficultyColor(std::string_view name) {
  if (name == "BASIC") {
    return IM_COL32(102, 222, 156, 255);
  }
  if (name == "NORMAL") {
    return IM_COL32(99, 184, 255, 255);
  }
  if (name == "HARD") {
    return IM_COL32(255, 111, 125, 255);
  }
  if (name == "MEGA") {
    return IM_COL32(196, 143, 255, 255);
  }
  return IM_COL32(184, 194, 207, 255);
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
  const auto y = textPairY(title, type::caption, label, type::small,
                           dimensions.y / (2 * unit(1)), 7.5f);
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
