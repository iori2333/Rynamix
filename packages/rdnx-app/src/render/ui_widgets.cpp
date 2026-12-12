#include "dnx/ui_widgets.h"
#include "dnx/app_state.h"
#include "dnx/model.h"
#include "dnx/ui_text.h"
#include <algorithm>
#include <array>
#include <format>
#include <optional>
namespace dnx::ui {
ImU32 judgeModeAccent(JudgeMode mode) {
  switch (mode) {
  case JudgeMode::Fixed:
    return optionAccent;
  case JudgeMode::Strict:
    return optionWarningAccent;
  default:
    return 0;
  }
}
float drawGameModeSummary(ImDrawList &draw, const AppState &state, float edgeX,
                          float centerY, TextAlignment alignment) {
  constexpr auto muted = IM_COL32(151, 178, 192, 255);
  constexpr auto gold = IM_COL32(255, 220, 145, 255);
  constexpr float fontSize = 24;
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
  const auto judgeMode = state.tutorial ? JudgeMode::Default : options.judgeMode;
  const char *judgeLabel =
      judgeMode == JudgeMode::Default ? "" : tr(judgeModeText(judgeMode));
  std::array optionLabels{
      TextLabel{!state.tutorial && options.mirror ? tr(TextId::OptionMirror) : "",
                muted},
      TextLabel{narrow, muted},
      TextLabel{!state.tutorial && options.bleed ? tr(TextId::OptionBleed) : "",
                optionWarningAccent},
      TextLabel{judgeLabel, judgeModeAccent(judgeMode)},
  };
  const SeparatedTextLine statusLine(statusLabels, fontSize, titleFont);
  const SeparatedTextLine optionLine(optionLabels, fontSize, titleFont);
  const float gap = statusLine.height() > 0 && optionLine.height() > 0 ? rowGap : 0;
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
  draw.AddText(
      ImGui::GetFont(), unit(fontSize),
      {p.x + left + unit(iconSpace - bounds.left),
       p.y + dimensions.y / 2 + unit(bounds.centeredY(0))},
      color, label);
}
bool actionButton(const char *id, const char *label, Icon type,
                  ImVec2 dimensions, bool primary, float fontSize) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  const auto edge = ImVec2{p.x + dimensions.x, p.y + dimensions.y};
  constexpr auto accent = IM_COL32(149, 237, 239, 255);
  selectionSurface(draw, p, edge, accent, primary, ImGui::IsItemHovered());
  if (primary) {
    draw.AddRectFilled(p, edge, IM_COL32(105, 222, 230, 32), unit(6));
  }
  buttonContent(draw, p, dimensions, label, fontSize,
                primary ? accent : IM_COL32(237, 247, 251, 255), type);
  return clicked;
}
bool choice(const char *id, const char *label, bool selected,
            ImVec2 dimensions) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  selectionSurface(draw, p, {p.x + dimensions.x, p.y + dimensions.y},
                   IM_COL32(149, 237, 239, 255), selected,
                   ImGui::IsItemHovered());
  buttonContent(draw, p, dimensions, label, 30, IM_COL32(237, 247, 251, 255),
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
  draw.AddRectFilled(p, edge, IM_COL32(7, 14, 24, selected ? 215 : 155),
                     unit(6));
  draw.AddRectFilled(p, edge,
                     (color & 0x00ffffff) | ((selected  ? 46u
                                              : hovered ? 30u
                                                        : 12u)
                                             << 24),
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
                       IM_COL32(174, 226, 239, 25), unit(9));
  }
  icon(draw, type, {p.x + dimensions.x / 2, p.y + dimensions.y / 2},
       unit(19.5f), IM_COL32(236, 246, 251, 255));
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
                     available ? color : IM_COL32(117, 128, 142, 80));
  const auto label = difficultyDisplayName(name, tr);
  draw.AddText(titleFont, unit(19.5f), {p.x + unit(18), p.y + unit(33)},
               available ? color : IM_COL32(117, 128, 142, 140), label.c_str());
  const auto number = available ? std::format("{:02}", level) : "—";
  text(draw, {p.x + unit(18), p.y + unit(60)}, 45,
       available ? IM_COL32(245, 247, 251, 255) : IM_COL32(117, 128, 142, 100),
       number.c_str(), titleFont);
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
  auto fill = IM_COL32(9, 17, 28, 165);
  if (accent) {
    const auto tint = ImGui::ColorConvertU32ToFloat4(accent);
    fill = ImGui::ColorConvertFloat4ToU32(
        {tint.x * .4f, tint.y * .4f, tint.z * .4f, .6f});
  }
  draw.AddRectFilled(p, edge, fill, unit(6));
  if (ImGui::IsItemHovered()) {
    const auto hover = (accent ? accent : IM_COL32(208, 224, 235, 255)) &
                       ~IM_COL32_A_MASK;
    draw.AddRectFilled(p, edge, hover | IM_COL32(0, 0, 0, 32), unit(6));
  }
  const auto color = accent ? accent : IM_COL32(160, 175, 188, 255);
  icon(draw, type, {p.x + unit(36), p.y + dimensions.y / 2}, unit(15), color);
  const auto y =
      textPairY(title, 24, label, 15, dimensions.y / (2 * unit(1)), 7.5f);
  text(draw, {p.x + unit(66), p.y + unit(y[0])}, 24, color, title);
  text(draw, {p.x + unit(66), p.y + unit(y[1])}, 15,
       accent ? IM_COL32_WHITE : IM_COL32(145, 166, 180, 255), label);
  return clicked;
}
bool playButton(ImVec2 dimensions, const char *label, bool available) {
  const auto p = ImGui::GetCursorScreenPos();
  ImGui::BeginDisabled(!available);
  const bool clicked = ImGui::InvisibleButton("##play", dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 edge{p.x + dimensions.x, p.y + dimensions.y};
  draw.AddRectFilled(
      p, edge,
      available ? IM_COL32(109, 209, 216, ImGui::IsItemHovered() ? 245 : 220)
                : IM_COL32(72, 90, 103, 190),
      unit(6));
  buttonContent(draw, p, dimensions, label, 36,
                available ? IM_COL32(6, 42, 53, 255)
                          : IM_COL32(174, 190, 197, 255),
                Icon::Play);
  ImGui::EndDisabled();
  return clicked;
}
} // namespace dnx::ui
