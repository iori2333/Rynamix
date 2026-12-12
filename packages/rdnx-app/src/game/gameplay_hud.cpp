#include "dnx/gameplay_hud.h"
#include "dnx/animation.h"
#include "dnx/app_state.h"
#include "dnx/gameplay_theme.h"
#include "dnx/resources.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <format>
#include <utility>

namespace dnx {
namespace {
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
                 float right, ImVec4 tint, float featherWidth = 0) {
  constexpr float height = 96;
  const float feather = std::min(featherWidth, (right - left) / 2);
  auto color = [&](float opacity) {
    return ImGui::ColorConvertFloat4ToU32(
        {tint.x, tint.y, tint.z, tint.w * opacity});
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
void drawSongProgress(ImDrawList &draw, const Canvas &canvas, const Texture &body,
                      const Texture &head, float progress, float pianoLineHeight) {
  constexpr float width = 1280;
  constexpr float headBefore = 8, headAfter = 15;
  const float height = 3 + .415f * pianoLineHeight;
  const float tip = width * progress;
  const float bodyEnd = tip - headBefore;
  draw.PushClipRect(canvas.origin, canvas.position(width, height), true);
  if (bodyEnd > 0) {
    draw.AddImage(texture(body), canvas.origin, canvas.position(bodyEnd, height));
  }
  draw.AddImage(texture(head), canvas.position(bodyEnd, 0),
                canvas.position(tip + headAfter, height));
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
  auto [body, head] = theme.group<2>(renderer, "layout.progress", {"body", "head"});
  progressBody_ = std::move(body);
  progressHead_ = std::move(head);
}
void GameplayHud::number(ImDrawList &draw, const Layout &layout,
                         std::string_view value, float edgeX,
                         Alignment alignment) const {
  constexpr float worldToCanvas = 720.f / 1080;
  const float width = layout.digitSize.x * worldToCanvas;
  const float height = layout.digitSize.y * worldToCanvas;
  const float spacing = layout.digitSpacing * worldToCanvas;
  // Size the glyph inside the existing cell and keep its original right inset.
  const float fontSize = height * .98f;
  const auto zero = ui::textBounds("0", fontSize, ui::titleFont);
  const float y = 48 - height * .03f - (zero.top + zero.bottom) / 2;
  const float digitRight = width * .73f;
  float x = edgeX + (alignment == Alignment::Right
                         ? -width
                         : spacing * (static_cast<float>(value.size()) - 1));
  for (auto i = value.rbegin(); i != value.rend(); ++i) {
    const std::string_view digit(&*i, 1);
    const auto bounds = ui::textBounds(digit, fontSize, ui::titleFont);
    draw.AddText(ui::titleFont, ui::unit(fontSize),
                 ui::position(x + digitRight - bounds.right, y), IM_COL32_WHITE,
                 digit.data(), digit.data() + digit.size());
    x -= spacing;
  }
}
void GameplayHud::update(bool paused, double dt) {
  pauseProgress_ = std::clamp(pauseProgress_ + static_cast<float>(dt / .22) *
                                                   (paused ? 1 : -1),
                              0.f, 1.f);
}
GameplayAction GameplayHud::draw(const AppState &st, const Score &score,
                                 const Health &health, int combo,
                                 bool interactive) const {
  auto &draw = *ImGui::GetForegroundDrawList();
  constexpr auto white = IM_COL32(239, 247, 251, 255);
  constexpr auto muted = IM_COL32(163, 188, 201, 255);
  const auto canvas = gameplayCanvas(st.render);
  hudGradient(draw, canvas, 0, 1280, {0, 0, 0, 144 / 255.f});
  if (!st.tutorial && st.gameOptions().bleed) {
    const float halfWidth = 640 * health.fraction();
    hudGradient(draw, canvas, 640 - halfWidth, 640 + halfWidth,
                {210 / 255.f, 24 / 255.f, 38 / 255.f, 96 / 255.f},
                std::min(64.f, 640 - halfWidth));
  }
  const float sideLine = st.layout.sideLine.center.x;
  constexpr float sideGap = 32;
  number(draw, st.layout,
         std::to_string(score.value()), (960 - sideLine) * 720 / 1080 + sideGap,
         Alignment::Left);
  number(draw, st.layout,
         std::to_string(combo), (960 + sideLine) * 720 / 1080 - sideGap,
         Alignment::Right);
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
  constexpr float footerMargin = 24;
  constexpr float rightEdge = 1280 - footerMargin;
  const float statusWidth = ui::drawGameModeSummary(
      draw, st, rightEdge, footerCenter, ui::TextAlignment::Right);

  const auto tr = st.settings.texts();
  const char *title =
      st.tutorial ? tr(TextId::Tutorial) : st.chart.songName.c_str();
  const float titleWidth =
      ImGui::GetFont()->CalcTextSizeA(ui::unit(28), FLT_MAX, 0, title).x;
  const float maxTitleWidth =
      std::min(950.f, rightEdge - statusWidth - 2 * footerMargin);
  const float titleSize =
      28 * std::min(1.f, ui::unit(maxTitleWidth) / titleWidth);
  const auto difficulty =
      st.tutorial
          ? std::string(tr(tutorialHint(st.nowBars)))
          : std::format("{} {}", difficultyDisplayName(st.chart.difficulty, tr),
                        st.chart.level);
  const auto infoY = ui::textPairY(title, titleSize, difficulty, 18,
                                   footerCenter, 10, nullptr, ui::titleFont);
  label(draw, footerMargin, infoY[0], titleSize, white, title);
  label(draw, footerMargin, infoY[1], 18,
        st.tutorial ? muted : ui::difficultyColor(st.chart.difficulty),
        difficulty, ui::titleFont);

  const float pauseOpacity = smoothStep(pauseProgress_);
  if (interactive) {
    draw.AddRectFilled(canvas.origin, canvas.position(1280, 720),
                       IM_COL32(0, 0, 0, static_cast<int>(145 * pauseOpacity)));
  }
  const float pianoLineHeight =
      pianoLine.size.y * 720 / 1080;
  drawSongProgress(draw, canvas, progressBody_, progressHead_, progress,
                   pianoLineHeight);
  const float height = ui::target(80);
  const float centerY = 8 + height / (2 * ui::unit(1));
  const float iconRadius = ui::unit(23);
  if (!interactive) {
    ui::icon(draw, ui::Icon::Pause, ui::position(640, centerY), iconRadius,
             white);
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
    const auto color =
        IM_COL32(239, 247, 251, static_cast<int>(255 * pauseOpacity));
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
           iconRadius, white);
  ImGui::End();
  return clicked ? GameplayAction::TogglePlayback : action;
}
} // namespace dnx
