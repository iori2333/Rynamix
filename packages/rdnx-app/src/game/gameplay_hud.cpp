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
struct Canvas {
  ImVec2 origin;
  ImVec2 scale;

  ImVec2 position(float x, float y) const {
    return {origin.x + x * scale.x, origin.y + y * scale.y};
  }
};
Canvas gameplayCanvas(const Renderer &renderer) {
  ImVec2 topLeft, bottomRight;
  if (!SDL_RenderCoordinatesToWindow(renderer.handle(), 0, 0, &topLeft.x,
                                     &topLeft.y) ||
      !SDL_RenderCoordinatesToWindow(renderer.handle(), renderer.logicalW(),
                                     renderer.logicalH(), &bottomRight.x,
                                     &bottomRight.y)) {
    topLeft = ui::position(0, 0);
    bottomRight = ui::position(1280, 720);
  }
  return {
      topLeft,
      {(bottomRight.x - topLeft.x) / 1280, (bottomRight.y - topLeft.y) / 720}};
}
void hudGradient(ImDrawList &draw, const Canvas &canvas, float left,
                 float right, Color tint, float featherWidth = 0) {
  constexpr float height = 96;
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
    draw.AddRectFilledMultiColor(
        canvas.position(left + feather, height * top),
        canvas.position(right - feather, height * bottom), upper, upper, lower,
        lower);
    if (feather > 0) {
      draw.AddRectFilledMultiColor(
          canvas.position(left, height * top),
          canvas.position(left + feather, height * bottom), clear, upper, lower,
          clear);
      draw.AddRectFilledMultiColor(
          canvas.position(right - feather, height * top),
          canvas.position(right, height * bottom), upper, clear, clear, lower);
    }
  }
}
void drawSongProgress(ImDrawList &draw, const Canvas &canvas,
                      const Texture &body, const Texture &head,
                      float progress) {
  constexpr float width = 1280;
  const float height = static_cast<float>(body.h);
  const float tip = width * progress;
  const float halfHead = head.w * .5f;
  const float bodyEnd = tip - halfHead;
  draw.PushClipRect(canvas.origin, canvas.position(width, height), true);
  if (bodyEnd > 0)
    draw.AddImage(texture(body), canvas.origin, canvas.position(bodyEnd, height));
  draw.AddImage(texture(head), canvas.position(bodyEnd, 0),
                canvas.position(tip + halfHead, height));
  draw.PopClipRect();
}
TextId tutorialHint(double bars) {
  if (bars < 4) {
    return TextId::TutorialIntro;
  }
  if (bars < 9) {
    return TextId::TutorialTap;
  }
  if (bars < 13) {
    return TextId::TutorialHold;
  }
  if (bars < 18) {
    return TextId::TutorialChain;
  }
  if (bars < 21) {
    return TextId::TutorialSideIntro;
  }
  if (bars < 25) {
    return TextId::TutorialRight;
  }
  if (bars < 29.5) {
    return TextId::TutorialMixer;
  }
  return TextId::TutorialEnd;
}

} // namespace
void GameplayHud::load(Renderer &renderer, const GameplayTheme &theme) {
  progress_ = loadProgressStrip(renderer, theme);
  colors_ = theme.hudColors;
}
void GameplayHud::number(ImDrawList &draw, const Layout &layout,
                         std::string_view value, float edgeX,
                         Alignment alignment, Color color) const {
  constexpr float worldToCanvas = 720.f / 1080;
  const float width = layout.digitSize.x * worldToCanvas;
  const float height = layout.digitSize.y * worldToCanvas;
  const float spacing = layout.digitSpacing * worldToCanvas;
  // Size the glyph inside the existing cell and keep its original right inset.
  constexpr float fontScale = .98f, rightAnchor = .73f;
  constexpr float centerY = 48, baselineShift = .03f;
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
  constexpr float healthFeather = 64;
  const auto iconColor = packed(colors_.icon);
  const auto canvas = gameplayCanvas(st.render);
  hudGradient(draw, canvas, 0, 1280, colors_.topGradient);
  if (!st.tutorial && st.gameOptions().bleed) {
    const float halfWidth = 640 * health.fraction();
    hudGradient(draw, canvas, 640 - halfWidth, 640 + halfWidth,
                colors_.healthGradient,
                std::min(healthFeather, 640 - halfWidth));
  }
  const float sideLine = st.layout.sideLine.center.x;
  constexpr float sideGap = 32;
  number(draw, st.layout, std::to_string(score.value()),
         (960 - sideLine) * 720 / 1080 + sideGap, Alignment::Left,
         colors_.score);
  number(draw, st.layout, std::to_string(combo),
         (960 + sideLine) * 720 / 1080 - sideGap, Alignment::Right,
         colors_.combo);
  const double duration = st.audio.isLoaded()
                              ? st.audio.duration()
                              : audioSeconds(st.chart.lastNoteTime(), st.chart);
  const float progress = duration > 0
                             ? static_cast<float>(std::clamp(
                                   audioSeconds(st.nowBars, st.chart) / duration,
                                   0.0, 1.0))
                             : 0;
  const auto &pianoLine = st.layout.pianoLine;
  const float footerTop = (540 - pianoLine.center.y) * 720 / 1080;
  const float footerCenter = (footerTop + 720) / 2;
  constexpr float footerMargin = 24, titleLimit = 950, lineGap = 10;
  constexpr float titleFontSize = 28, subtitleFontSize = 18;
  constexpr float rightEdge = 1280 - footerMargin;
  const float statusWidth = ui::drawGameModeSummary(
      draw, st, rightEdge, footerCenter, ui::TextAlignment::Right);

  const auto tr = st.settings.texts();
  const char *title =
      st.tutorial ? tr(TextId::Tutorial) : st.chart.songName.c_str();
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
          ? std::string(tr(tutorialHint(st.nowBars)))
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
    draw.AddRectFilled(canvas.origin, canvas.position(1280, 720),
                       packed(colors_.pauseOverlay, pauseOpacity));
  }
  drawSongProgress(draw, canvas, progress_.body, progress_.head, progress);
  const float height = ui::target(80);
  const float centerY = 8 + height / (2 * ui::unit(1));
  const float iconRadius = ui::unit(23);
  if (!interactive) {
    ui::icon(draw, ui::Icon::Pause, ui::position(640, centerY), iconRadius,
             iconColor);
    return GameplayAction::None;
  }
  GameplayAction action = GameplayAction::None;
  const float pauseWidth = ui::target(76);
  const float spacing = std::max(92.f, pauseWidth / ui::unit(1) + 12);
  auto placeControl = [&](float centerX, float width) {
    const auto center = ui::position(centerX, centerY);
    ImGui::SetNextWindowPos({center.x - width / 2, center.y - height / 2});
    ImGui::SetNextWindowSize({width, height});
  };
  auto pauseControl = [&](const char *id, ui::Icon icon, float x) {
    const float width = ui::target(72);
    placeControl(x, width);
    const auto flags = ui::pageFlags | ImGuiWindowFlags_NoScrollbar |
                       (st.playing ? ImGuiWindowFlags_NoInputs : 0);
    ImGui::Begin(id, nullptr, flags);
    const bool pressed = ImGui::InvisibleButton("##action", {width, height});
    const auto color = packed(colors_.icon, pauseOpacity);
    ui::icon(draw, icon, ui::position(x, centerY), ui::unit(20), color);
    ImGui::End();
    return pressed;
  };
  if (pauseProgress_ > 0) {
    if (pauseControl("##pauseLibrary", ui::Icon::Back, 640 - spacing)) {
      action = GameplayAction::Library;
    }
    if (pauseControl("##pauseRestart", ui::Icon::Retry, 640 + spacing)) {
      action = GameplayAction::Restart;
    }
  }
  placeControl(640, pauseWidth);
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
