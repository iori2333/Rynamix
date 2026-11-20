#include "dnx/gameplay_hud.h"
#include "dnx/app_state.h"
#include "dnx/resources.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <format>
#include <vector>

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
using ui::TextBounds;
TextBounds textBounds(const std::string &text, float size,
                      ImFont *font = ImGui::GetFont()) {
  return ui::textBounds(text, size, font);
}
const char *tutorialHint(double bars) {
  if (bars < 4) {
    return "跟随演示，认识三面轨道";
  }
  if (bars < 9) {
    return "单点音符：到达判定线时点击";
  }
  if (bars < 13) {
    return "长按音符：持续按住，直到尾端";
  }
  if (bars < 18) {
    return "滑动音符：跟随音符连续滑动";
  }
  if (bars < 21) {
    return "接下来，观察右侧轨道";
  }
  if (bars < 25) {
    return "右侧轨道：在侧边判定线上点击或长按";
  }
  if (bars < 29.5) {
    return "左侧滑轨：跟随音符上下移动滑块";
  }
  return "教程完成，音乐结束后返回设置";
}

} // namespace
void GameplayHud::load(Renderer &renderer) {
  pause_ =
      renderer.loadImage(gameAssets / "images/hud" / "_mp_pause_pause.png");
  for (std::size_t i = 0; i < digits_.size(); ++i) {
    digits_[i] = renderer.loadImage(gameAssets / "images/hud" /
                                    std::format("numbers_{}.png", i));
  }
}
void GameplayHud::number(ImDrawList &draw, const Layout &layout,
                         std::string_view root, const std::string &value,
                         float edgeX, Alignment alignment) const {
  constexpr float worldToCanvas = 720.f / 1080;
  const float originalY = layout.node(root).worldY;
  const auto &edgeNode = layout.node(std::format(
      "{}/{}", root, alignment == Alignment::Right ? 0 : value.size() - 1));
  const auto &edgeSprite = edgeNode.sprite.value();
  const float edgeWidth = edgeSprite.size.x * edgeNode.scaleX * worldToCanvas;
  const float originalEdge =
      (edgeNode.worldX + 960) * worldToCanvas +
      edgeWidth * (alignment == Alignment::Right ? 1 - edgeSprite.pivot.x
                                                 : -edgeSprite.pivot.x);
  const float offsetX = edgeX - originalEdge;
  for (std::size_t i = 0; i < value.size(); ++i) {
    const auto &node = layout.node(std::format("{}/{}", root, i));
    const auto &sprite = node.sprite.value();
    const float width = sprite.size.x * node.scaleX * worldToCanvas;
    const float height = sprite.size.y * node.scaleY * worldToCanvas;
    const float x =
        (node.worldX + 960) * worldToCanvas - width * sprite.pivot.x + offsetX;
    const float y = 48 - (node.worldY - originalY) * worldToCanvas -
                    height * (1 - sprite.pivot.y);
    const auto color = ImGui::ColorConvertFloat4ToU32(
        {sprite.color[0], sprite.color[1], sprite.color[2], sprite.color[3]});
    const auto &digit = digits_[value[value.size() - i - 1] - '0'];
    draw.AddImage(texture(digit), ui::position(x, y),
                  ui::position(x + width, y + height), {0, 0}, {1, 1}, color);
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
  if (!st.tutorial && st.settings.gameOptions.bleed) {
    const float halfWidth = 640 * health.fraction();
    hudGradient(draw, canvas, 640 - halfWidth, 640 + halfWidth,
                {210 / 255.f, 24 / 255.f, 38 / 255.f, 96 / 255.f},
                std::min(64.f, 640 - halfWidth));
  }
  const float sideLine = st.layout.node("Region_Pad/_mp_region_line").worldX;
  constexpr float sideGap = 32;
  number(draw, st.layout,
         "MapPlayer/Grade/GradeLeft/ScoreMeter/Wrap/NumberView",
         std::to_string(score.value()), (960 - sideLine) * 720 / 1080 + sideGap,
         Alignment::Left);
  number(draw, st.layout,
         "MapPlayer/Grade/GradeRight/ComboMeter/outerWarp/warp",
         std::to_string(combo), (960 + sideLine) * 720 / 1080 - sideGap,
         Alignment::Right);
  const double duration = st.audio.isLoaded()
                              ? st.audio.duration()
                              : audioSeconds(st.chart.lastNoteTime(), st.chart);
  const float progress = static_cast<float>(
      std::clamp(audioSeconds(st.nowBars, st.chart) / duration, 0.0, 1.0));
  draw.AddRectFilled(canvas.origin, canvas.position(1280 * progress, 2),
                     IM_COL32(140, 218, 230, 220));

  const float titleWidth =
      ImGui::GetFont()
          ->CalcTextSizeA(ui::unit(28), FLT_MAX, 0, st.chart.songName.c_str())
          .x;
  const float titleSize = 28 * std::min(1.f, ui::unit(950) / titleWidth);
  const float footerTop =
      (540 -
       st.layout.node("MapPlayer/Center/Region_Piano/_mp_region_line").worldY) *
      720 / 1080;
  const float footerCenter = (footerTop + 720) / 2;
  const auto difficulty =
      st.tutorial
          ? std::string(tutorialHint(st.nowBars))
          : std::format("{} {}", difficultyDisplayName(st.chart.difficulty),
                        st.chart.level);
  const auto titleBounds = textBounds(st.chart.songName, titleSize, nullptr);
  const auto difficultyBounds = textBounds(difficulty, 18, ui::titleFont);
  const float infoTop =
      footerCenter -
      (titleBounds.height() + 10 + difficultyBounds.height()) / 2;
  label(draw, 24, infoTop - titleBounds.top, titleSize, white,
        st.chart.songName, nullptr);
  label(draw, 24, infoTop + titleBounds.height() + 10 - difficultyBounds.top,
        18, st.tutorial ? muted : ui::difficultyColor(st.chart.difficulty),
        difficulty, ui::titleFont);

  struct StatusLine {
    std::string text;
    ImU32 color;
    TextBounds bounds;
  };
  std::vector<StatusLine> statuses;
  float statusHeight = 0;
  auto appendStatus = [&](std::string text, ImU32 color) {
    const auto bounds = textBounds(text, 20, ui::titleFont);
    statusHeight += bounds.height();
    statuses.push_back({std::move(text), color, bounds});
  };
  if (st.tutorial) {
    appendStatus("TUTORIAL", muted);
  } else if (st.replay) {
    appendStatus("REPLAY", IM_COL32(255, 211, 112, 255));
  } else if (st.settings.gameOptions.autoplay.mode != AutoMode::Off) {
    appendStatus(autoModeName(st.settings.gameOptions.autoplay.mode),
                 IM_COL32(255, 211, 112, 255));
  }
  std::string modifiers;
  if (!st.tutorial && st.settings.gameOptions.mirror) {
    modifiers = "MIRROR";
  }
  if (!st.tutorial && st.settings.gameOptions.narrow != NarrowMode::Off) {
    if (!modifiers.empty()) {
      modifiers += "   /   ";
    }
    modifiers +=
        std::format("NARROW {}", narrowName(st.settings.gameOptions.narrow));
  }
  if (!modifiers.empty()) {
    appendStatus(std::move(modifiers), white);
  }
  appendStatus(std::format("SPEED {:.2f}x", st.settings.scrollSpeed), white);
  statusHeight += 7 * (statuses.size() - 1);
  float statusY = footerCenter - statusHeight / 2;
  for (const auto &status : statuses) {
    const float width =
        ui::titleFont
            ->CalcTextSizeA(ui::unit(20), FLT_MAX, 0, status.text.c_str())
            .x /
        ui::unit(1);
    label(draw, 1256 - width, statusY - status.bounds.top, 20, status.color,
          status.text, ui::titleFont);
    statusY += status.bounds.height() + 7;
  }
  if (!interactive) {
    draw.AddImage(texture(pause_), ui::position(627, 26),
                  ui::position(653, 70));
    return GameplayAction::None;
  }
  const float pauseOpacity =
      pauseProgress_ * pauseProgress_ * (3 - 2 * pauseProgress_);
  draw.AddRectFilled(canvas.origin, canvas.position(1280, 720),
                     IM_COL32(0, 0, 0, static_cast<int>(145 * pauseOpacity)));
  GameplayAction action = GameplayAction::None;
  const float height = ui::target(80);
  const float pauseWidth = ui::target(76);
  const float centerY = 8 + height / (2 * ui::unit(1));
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
  auto &button = draw;
  const auto center = ui::position(640, centerY);
  if (st.playing) {
    button.AddImage(texture(pause_), ui::position(627, centerY - 22),
                    ui::position(653, centerY + 22));
  } else {
    ui::icon(button, ui::Icon::Play, center, ui::unit(23), white);
  }
  ImGui::End();
  return clicked ? GameplayAction::TogglePlayback : action;
}
} // namespace dnx
