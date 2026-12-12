#include "dnx/gameplay_hud.h"
#include "dnx/animation.h"
#include "dnx/app_state.h"
#include "dnx/resources.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <format>

namespace dnx {
namespace {
ImU32 packed(Color color, float opacity = 1.f) {
  return IM_COL32(color.r, color.g, color.b,
                  static_cast<int>(color.a * opacity));
}
ImTextureRef texture(const Texture &value) {
  return ImTextureRef{
      static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(value.tex))};
}
void label(ImDrawList &draw, float x, float y, float size, ImU32 color,
           const std::string &value, ImFont *font = nullptr) {
  draw.AddText(font ? font : ImGui::GetFont(), ui::unit(size),
               ui::position(x, y), color, value.c_str());
}
void hudGradient(ImDrawList &draw, float left, float right, Color tint,
                 float featherWidth = 0) {
  constexpr float height = 144;
  const float feather = std::min(featherWidth, (right - left) / 2);
  auto color = [&](float opacity) {
    return ImGui::ColorConvertFloat4ToU32({tint.r / 255.f, tint.g / 255.f,
                                           tint.b / 255.f,
                                           tint.a / 255.f * opacity});
  };
  const auto clear = color(0);
  constexpr int bands = 16;
  for (int i = 0; i < bands; ++i) {
    const float top = i / static_cast<float>(bands),
                bottom = (i + 1) / static_cast<float>(bands);
    const auto upper = color(1 - top), lower = color(1 - bottom);
    draw.AddRectFilledMultiColor(ui::position(left + feather, height * top),
                                 ui::position(right - feather, height * bottom),
                                 upper, upper, lower, lower);
    if (feather > 0) {
      draw.AddRectFilledMultiColor(
          ui::position(left, height * top),
          ui::position(left + feather, height * bottom), clear, upper, lower,
          clear);
      draw.AddRectFilledMultiColor(ui::position(right - feather, height * top),
                                   ui::position(right, height * bottom), upper,
                                   clear, clear, lower);
    }
  }
}
void drawSongProgress(ImDrawList &draw, const Texture &body,
                      const Texture &head, float progress) {
  constexpr float width = canvas::width;
  const float height = static_cast<float>(body.h);
  const float tip = width * progress;
  const float halfHead = head.w * .5f;
  const float bodyEnd = tip - halfHead;
  draw.PushClipRect(ui::canvasOrigin, ui::position(width, height), true);
  if (bodyEnd > 0)
    draw.AddImage(texture(body), ui::canvasOrigin,
                  ui::position(bodyEnd, height));
  draw.AddImage(texture(head), ui::position(bodyEnd, 0),
                ui::position(tip + halfHead, height));
  draw.PopClipRect();
}
} // namespace
void GameplayHud::load(Renderer &renderer, const GameplayTheme &theme) {
  progress_ = loadProgressStrip(renderer, theme);
  colors_ = theme.hudColors;
}
void GameplayHud::number(ImDrawList &draw, const Layout &layout,
                         std::string_view value, float edgeX,
                         Alignment alignment, Color color) const {
  const float width = layout.digitSize.x;
  const float height = layout.digitSize.y;
  const float spacing = layout.digitSpacing;
  // Size the glyph inside the existing cell and keep its original right inset.
  constexpr float fontScale = .98f, rightAnchor = .73f;
  constexpr float centerY = 72, baselineShift = .03f;
  const float fontSize = height * fontScale;
  const auto zero = ui::textBounds("0", fontSize, ui::titleFont);
  const float y =
      centerY - height * baselineShift - (zero.top + zero.bottom) / 2;
  const float digitRight = width * rightAnchor;
  float x = edgeX + (alignment == Alignment::Right
                         ? -width
                         : spacing * (static_cast<float>(value.size()) - 1));
  for (auto i = value.rbegin(); i != value.rend(); ++i) {
    const std::string_view digit(&*i, 1);
    const auto bounds = ui::textBounds(digit, fontSize, ui::titleFont);
    draw.AddText(ui::titleFont, ui::unit(fontSize),
                 ui::position(x + digitRight - bounds.right, y), packed(color),
                 digit.data(), digit.data() + digit.size());
    x -= spacing;
  }
}
void GameplayHud::update(bool paused, double dt) {
  constexpr double fadeSeconds = .22;
  pauseProgress_ = std::clamp(
      pauseProgress_ + static_cast<float>(dt / fadeSeconds) * (paused ? 1 : -1),
      0.f, 1.f);
}
GameplayAction GameplayHud::draw(const AppState &st, const Score &score,
                                 const Health &health, int combo,
                                 bool interactive) const {
  auto &draw = *ImGui::GetForegroundDrawList();
  constexpr float healthFeather = 96;
  const auto iconColor = packed(colors_.icon);
  hudGradient(draw, 0, canvas::width, colors_.topGradient);
  if (!st.tutorial && st.gameOptions().bleed) {
    const float halfWidth = canvas::centerX * health.fraction();
    hudGradient(draw, canvas::centerX - halfWidth, canvas::centerX + halfWidth,
                colors_.healthGradient,
                std::min(healthFeather, canvas::centerX - halfWidth));
  }
  const float sideLine = st.layout.sideLine.center.x;
  constexpr float sideGap = 48;
  number(draw, st.layout, std::to_string(score.value()),
         canvas::mirrorX(sideLine) + sideGap, Alignment::Left, colors_.score);
  number(draw, st.layout, std::to_string(combo), sideLine - sideGap,
         Alignment::Right, colors_.combo);
  const double duration = st.audio.isLoaded()
                              ? st.audio.duration()
                              : audioSeconds(st.chart.lastNoteTime(), st.chart);
  const float progress = duration > 0
                             ? static_cast<float>(std::clamp(
                                   audioSeconds(st.nowBars, st.chart) / duration,
                                   0.0, 1.0))
                             : 0;
  const auto &pianoLine = st.layout.pianoLine;
  const float footerTop = pianoLine.center.y;
  const float footerCenter = (footerTop + canvas::height) / 2;
  constexpr float footerMargin = 36, titleLimit = 1425, lineGap = 15;
  constexpr float titleFontSize = 42, subtitleFontSize = 27;
  constexpr float rightEdge = canvas::width - footerMargin;
  const float statusWidth = ui::drawGameModeSummary(
      draw, st, rightEdge, footerCenter, ui::TextAlignment::Right);

  const auto tr = st.settings.texts();
  const char *title = st.chart.songName.c_str();
  const float titleWidth =
      ImGui::GetFont()
          ->CalcTextSizeA(ui::unit(titleFontSize), FLT_MAX, 0, title)
          .x;
  const float maxTitleWidth =
      std::min(titleLimit, rightEdge - statusWidth - 2 * footerMargin);
  const float titleSize =
      titleFontSize * std::min(1.f, ui::unit(maxTitleWidth) / titleWidth);
  const auto difficulty =
      st.tutorial
          ? st.tutorial->at(st.nowBars)
          : std::format("{} {}", difficultyDisplayName(st.chart.difficulty, tr),
                        st.chart.level);
  const auto infoY =
      ui::textPairY(title, titleSize, difficulty, subtitleFontSize,
                    footerCenter, lineGap, nullptr, ui::titleFont);
  label(draw, footerMargin, infoY[0], titleSize, packed(colors_.title), title);
  label(draw, footerMargin, infoY[1], subtitleFontSize,
        st.tutorial ? packed(colors_.subtitle)
                    : ui::difficultyColor(st.chart.difficulty),
        difficulty, ui::titleFont);

  const float pauseOpacity = smoothStep(pauseProgress_);
  if (interactive) {
    draw.AddRectFilled(ui::canvasOrigin,
                       ui::position(canvas::width, canvas::height),
                       packed(colors_.pauseOverlay, pauseOpacity));
  }
  drawSongProgress(draw, progress_.body, progress_.head, progress);
  const float height = ui::target(120);
  const float centerY = 12 + height / (2 * ui::unit(1));
  const float iconRadius = ui::unit(34.5f);
  if (!interactive) {
    ui::icon(draw, ui::Icon::Pause, ui::position(canvas::centerX, centerY),
             iconRadius, iconColor);
    return GameplayAction::None;
  }
  GameplayAction action = GameplayAction::None;
  const float pauseWidth = ui::target(114);
  const float spacing = std::max(138.f, pauseWidth / ui::unit(1) + 18);
  auto placeControl = [&](float centerX, float width) {
    const auto center = ui::position(centerX, centerY);
    ImGui::SetNextWindowPos({center.x - width / 2, center.y - height / 2});
    ImGui::SetNextWindowSize({width, height});
  };
  auto pauseControl = [&](const char *id, ui::Icon icon, float x) {
    const float width = ui::target(108);
    placeControl(x, width);
    const auto flags = ui::pageFlags | ImGuiWindowFlags_NoScrollbar |
                       (st.playing ? ImGuiWindowFlags_NoInputs : 0);
    ImGui::Begin(id, nullptr, flags);
    const bool pressed = ImGui::InvisibleButton("##action", {width, height});
    const auto color = packed(colors_.icon, pauseOpacity);
    ui::icon(draw, icon, ui::position(x, centerY), ui::unit(30), color);
    ImGui::End();
    return pressed;
  };
  if (pauseProgress_ > 0) {
    if (pauseControl("##pauseLibrary", ui::Icon::Back,
                     canvas::centerX - spacing)) {
      action = GameplayAction::Library;
    }
    if (pauseControl("##pauseRestart", ui::Icon::Retry,
                     canvas::centerX + spacing)) {
      action = GameplayAction::Restart;
    }
  }
  placeControl(canvas::centerX, pauseWidth);
  ImGui::Begin("##gamePause", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoScrollbar);
  const bool clicked = ImGui::InvisibleButton("##toggle", {pauseWidth, height});
  const auto min = ImGui::GetItemRectMin();
  const auto max = ImGui::GetItemRectMax();
  const ImVec2 center{(min.x + max.x) / 2, (min.y + max.y) / 2};
  ui::icon(draw, st.playing ? ui::Icon::Pause : ui::Icon::Play, center,
           iconRadius, iconColor);
  ImGui::End();
  return clicked ? GameplayAction::TogglePlayback : action;
}
} // namespace dnx
