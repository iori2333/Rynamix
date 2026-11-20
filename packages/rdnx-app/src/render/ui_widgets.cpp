#include "dnx/ui_widgets.h"
#include "dnx/model.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <format>
#include <numbers>
#include <optional>
namespace dnx::ui {
TextBounds textBounds(std::string_view text, float size, ImFont *selectedFont) {
  ImGui::PushFont(selectedFont ? selectedFont : ImGui::GetFont(), size);
  auto &font = *ImGui::GetFontBaked();
  TextBounds bounds{FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX};
  const char *cursor = text.data();
  const char *end = cursor + text.size();
  float x = 0;
  while (cursor < end) {
    const auto &glyph = *font.FindGlyph(SDL_StepUTF8(&cursor, nullptr));
    if (glyph.Visible) {
      bounds.left = std::min(bounds.left, x + glyph.X0);
      bounds.right = std::max(bounds.right, x + glyph.X1);
      bounds.top = std::min(bounds.top, glyph.Y0);
      bounds.bottom = std::max(bounds.bottom, glyph.Y1);
    }
    x += glyph.AdvanceX;
  }
  ImGui::PopFont();
  const float scale = unit(1);
  return {bounds.left / scale, bounds.top / scale, bounds.right / scale,
          bounds.bottom / scale};
}
std::array<float, 2> textPairY(std::string_view title, float titleSize,
                               std::string_view detail, float detailSize,
                               float height, float gap, ImFont *font) {
  const auto first = textBounds(title, titleSize, font);
  const auto second = textBounds(detail, detailSize, font);
  const float top = (height - first.height() - gap - second.height()) / 2;
  return {top - first.top, top + first.height() + gap - second.top};
}
void buttonContent(ImDrawList &draw, ImVec2 p, ImVec2 dimensions,
                   const char *label, float fontSize, ImU32 color,
                   std::optional<Icon> type) {
  const auto bounds = textBounds(label, fontSize);
  const float iconSpace = type ? 36.f : 0.f;
  const float left = (dimensions.x - unit(bounds.width() + iconSpace)) / 2;
  if (type) {
    icon(draw, *type, {p.x + left + unit(10), p.y + dimensions.y / 2}, unit(10),
         color);
  }
  draw.AddText(
      ImGui::GetFont(), unit(fontSize),
      {p.x + left + unit(iconSpace - bounds.left),
       p.y + dimensions.y / 2 - unit((bounds.top + bounds.bottom) / 2)},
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
    draw.AddRectFilled(p, edge, IM_COL32(105, 222, 230, 32), unit(4));
  }
  buttonContent(draw, p, dimensions, label, fontSize,
                primary ? accent : IM_COL32(237, 247, 251, 255), type);
  return clicked;
}
bool choice(const char *label, bool selected, ImVec2 dimensions) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(label, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  selectionSurface(draw, p, {p.x + dimensions.x, p.y + dimensions.y},
                   IM_COL32(149, 237, 239, 255), selected,
                   ImGui::IsItemHovered());
  buttonContent(draw, p, dimensions, label, 20, IM_COL32(237, 247, 251, 255),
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
                     unit(4));
  draw.AddRectFilled(p, edge,
                     (color & 0x00ffffff) | ((selected  ? 46u
                                              : hovered ? 30u
                                                        : 12u)
                                             << 24),
                     unit(4));
  if (selected) {
    draw.AddRect(p, edge, color, unit(4), 0, unit(1.5f));
  }
}
void icon(ImDrawList &draw, Icon type, ImVec2 c, float r, ImU32 color) {
  const float stroke = unit(1.8f);
  auto p = [&](float x, float y) { return ImVec2{c.x + x * r, c.y + y * r}; };
  if (type == Icon::Settings) {
    for (int i = 0; i < 8; ++i) {
      const float a = i * std::numbers::pi_v<float> / 4;
      draw.AddLine(p(.76f * std::cos(a), .76f * std::sin(a)),
                   p(std::cos(a), std::sin(a)), color, stroke * 1.6f);
    }
    draw.AddCircle(c, r * .70f, color, 32, stroke);
    draw.AddCircle(c, r * .26f, color, 24, stroke);
  } else if (type == Icon::Close) {
    draw.AddLine(p(-.65f, -.65f), p(.65f, .65f), color, stroke);
    draw.AddLine(p(-.65f, .65f), p(.65f, -.65f), color, stroke);
  } else if (type == Icon::Back) {
    draw.AddLine(p(.4f, -.8f), p(-.4f, 0), color, stroke);
    draw.AddLine(p(-.4f, 0), p(.4f, .8f), color, stroke);
  } else if (type == Icon::Forward) {
    draw.AddLine(p(-.4f, -.8f), p(.4f, 0), color, stroke);
    draw.AddLine(p(.4f, 0), p(-.4f, .8f), color, stroke);
  } else if (type == Icon::Retry) {
    draw.PathArcTo(c, r * .82f, -.3f * std::numbers::pi_v<float>,
                   1.25f * std::numbers::pi_v<float>, 32);
    draw.PathStroke(color, 0, stroke);
    draw.AddTriangleFilled(p(-.37f, -.79f), p(-.51f, -.25f), p(-.91f, -.65f),
                           color);
  } else if (type == Icon::Replay) {
    draw.PathArcTo(c, r * .95f, -.35f * std::numbers::pi_v<float>,
                   1.35f * std::numbers::pi_v<float>, 28);
    draw.PathStroke(color, 0, stroke);
    draw.AddTriangleFilled(p(-.43f, -.86f), p(-1.f, -.73f),
                           p(-.6f, -.38f), color);
    draw.AddTriangleFilled(p(-.28f, -.43f), p(.47f, 0), p(-.28f, .43f),
                           color);
  } else if (type == Icon::Play) {
    draw.AddTriangleFilled(p(-.48f, -.72f), p(.75f, 0), p(-.48f, .72f), color);
  } else if (type == Icon::Sort) {
    draw.AddLine(p(-.9f, -.65f), p(.35f, -.65f), color, stroke);
    draw.AddLine(p(-.9f, 0), p(.1f, 0), color, stroke);
    draw.AddLine(p(-.9f, .65f), p(-.15f, .65f), color, stroke);
    draw.AddLine(p(.7f, -.25f), p(.7f, .85f), color, stroke);
    draw.AddLine(p(.35f, .5f), p(.7f, .85f), color, stroke);
    draw.AddLine(p(.7f, .85f), p(1.05f, .5f), color, stroke);
  } else if (type == Icon::Narrow) {
    draw.AddLine(p(-1, -.8f), p(-1, .8f), color, stroke);
    draw.AddLine(p(1, -.8f), p(1, .8f), color, stroke);
    draw.AddLine(p(-.8f, 0), p(-.15f, 0), color, stroke);
    draw.AddLine(p(.8f, 0), p(.15f, 0), color, stroke);
    draw.AddPolyline(
        std::array{p(-.45f, -.35f), p(-.1f, 0), p(-.45f, .35f)}.data(), 3,
        color, 0, stroke);
    draw.AddPolyline(
        std::array{p(.45f, -.35f), p(.1f, 0), p(.45f, .35f)}.data(), 3, color,
        0, stroke);
  } else if (type == Icon::Mirror) {
    draw.AddLine(p(0, -1), p(0, 1), color, stroke);
    draw.AddTriangle(p(-.28f, -.65f), p(-.95f, .65f), p(-.28f, .65f), color,
                     stroke);
    draw.AddTriangle(p(.28f, -.65f), p(.95f, .65f), p(.28f, .65f), color,
                     stroke);
  } else if (type == Icon::Bleed) {
    const std::array points{p(0, -1),       p(.58f, -.08f), p(.63f, .38f),
                            p(.35f, .85f),  p(0, 1),        p(-.35f, .85f),
                            p(-.63f, .38f), p(-.58f, -.08f)};
    draw.AddPolyline(points.data(), static_cast<int>(points.size()), color,
                     ImDrawFlags_Closed, stroke);
    draw.AddLine(p(-.23f, .25f), p(-.13f, .6f), color, stroke);
  } else if (type == Icon::Background) {
    draw.AddRect(p(-.9f, -.7f), p(.9f, .75f), color, unit(3), 0, stroke);
    draw.AddCircle(p(-.42f, .18f), r * .17f, color, 16, stroke);
    draw.AddPolyline(std::array{p(-.75f, .42f), p(-.25f, -.05f),
                                p(.05f, .25f)}
                         .data(),
                     3, color, 0, stroke);
    draw.AddPolyline(std::array{p(-.4f, .58f), p(.14f, -.02f),
                                p(.75f, .58f)}
                         .data(),
                     3, color, 0, stroke);
  } else {
    draw.AddCircle(c, r, color, 32, stroke);
    draw.AddPolyline(
        std::array{p(-.48f, 0), p(-.12f, .38f), p(.53f, -.4f)}.data(), 3, color,
        0, stroke);
  }
}
bool iconButton(const char *id, Icon type, ImVec2 dimensions) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  if (ImGui::IsItemHovered()) {
    draw.AddRectFilled(p, {p.x + dimensions.x, p.y + dimensions.y},
                       IM_COL32(174, 226, 239, 25), unit(6));
  }
  icon(draw, type, {p.x + dimensions.x / 2, p.y + dimensions.y / 2}, unit(13),
       IM_COL32(236, 246, 251, 255));
  return clicked;
}
bool difficulty(const char *id, std::string_view name, int level, bool selected,
                ImVec2 dimensions) {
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
  draw.AddRectFilled({p.x + unit(12), p.y + unit(12)},
                     {p.x + unit(30), p.y + unit(14)},
                     available ? color : IM_COL32(117, 128, 142, 80));
  const auto label = difficultyDisplayName(name);
  draw.AddText(titleFont, unit(13), {p.x + unit(12), p.y + unit(22)},
               available ? color : IM_COL32(117, 128, 142, 140), label.c_str());
  const auto number = available ? std::format("{:02}", level) : "—";
  text(draw, {p.x + unit(12), p.y + unit(40)}, 30,
       available ? IM_COL32(245, 247, 251, 255) : IM_COL32(117, 128, 142, 100),
       number.c_str(), titleFont);
  if (selected) {
    draw.AddTriangleFilled({edge.x - unit(15), p.y + unit(8)},
                           {edge.x - unit(8), p.y + unit(8)},
                           {edge.x - unit(8), p.y + unit(15)}, color);
  }
  return clicked;
}
bool mode(const char *id, const char *title, Icon type, bool enabled,
          bool fixed, ImVec2 dimensions, const char *detail) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton(id, dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddRectFilled(p, {p.x + dimensions.x, p.y + dimensions.y},
                     enabled ? IM_COL32(48, 100, 108, 150)
                             : IM_COL32(9, 17, 28, 165),
                     unit(4));
  const auto color =
      enabled ? IM_COL32(158, 239, 233, 255) : IM_COL32(160, 175, 188, 255);
  icon(draw, type, {p.x + unit(24), p.y + dimensions.y / 2}, unit(10), color);
  const char *subtitle = detail    ? detail
                         : fixed   ? "LOCKED ON"
                         : enabled ? "ON"
                                   : "OFF";
  const auto y = textPairY(title, 16, subtitle, 10, dimensions.y / unit(1), 5);
  text(draw, {p.x + unit(44), p.y + unit(y[0])}, 16, color, title);
  text(draw, {p.x + unit(44), p.y + unit(y[1])}, 10,
       IM_COL32(145, 166, 180, 255), subtitle);
  return clicked && !fixed;
}
bool playButton(ImVec2 dimensions) {
  const auto p = ImGui::GetCursorScreenPos();
  const bool clicked = ImGui::InvisibleButton("##play", dimensions);
  auto &draw = *ImGui::GetWindowDrawList();
  const ImVec2 edge{p.x + dimensions.x, p.y + dimensions.y};
  draw.AddRectFilled(
      p, edge, IM_COL32(109, 209, 216, ImGui::IsItemHovered() ? 245 : 220),
      unit(4));
  buttonContent(draw, p, dimensions, "开始", 24, IM_COL32(6, 42, 53, 255),
                Icon::Play);
  return clicked;
}
} // namespace dnx::ui
