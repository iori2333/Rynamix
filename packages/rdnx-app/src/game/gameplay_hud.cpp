#include "dnx/gameplay_hud.h"
#include "dnx/app_state.h"
#include "dnx/judgment_line.h"
#include "dnx/resources.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdint>
#include <format>
#include <span>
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
void drawSongProgress(ImDrawList &draw, const Canvas &canvas, float progress,
                      float pianoLineHeight) {
  constexpr float width = 1280;
  constexpr float coreHeight = 3;
  constexpr SDL_FColor core{229 / 255.f, 249 / 255.f, 1, 1};
  constexpr auto glow = std::span{judgment_line::piano}.last<4>();
  const auto glowY = [&](float at) {
    return coreHeight + (at - glow.front().position) * pianoLineHeight;
  };
  struct HeadStop {
    float x;
    int intensity;
  };
  constexpr std::array head{HeadStop{-8, 255}, HeadStop{-4, 235},
                            HeadStop{0, 158},  HeadStop{6, 65},
                            HeadStop{12, 14},  HeadStop{15, 0}};
  const float end = width * progress;
  const float bodyEnd = end + head.front().x;

  const auto vertexColor = [](SDL_FColor tint, int intensity) {
    return ImGui::ColorConvertFloat4ToU32(
        {tint.r, tint.g, tint.b, tint.a * intensity / 255.f});
  };
  const auto band = [&](float top, float bottom, SDL_FColor upper,
                        SDL_FColor lower) {
    if (bodyEnd > 0) {
      const auto upperColor = vertexColor(upper, 255);
      const auto lowerColor = vertexColor(lower, 255);
      draw.AddRectFilledMultiColor(canvas.position(0, top),
                                   canvas.position(bodyEnd, bottom), upperColor,
                                   upperColor, lowerColor, lowerColor);
    }
    for (std::size_t j = 1; j < head.size(); ++j) {
      const auto &left = head[j - 1];
      const auto &right = head[j];
      draw.AddRectFilledMultiColor(canvas.position(end + left.x, top),
                                   canvas.position(end + right.x, bottom),
                                   vertexColor(upper, left.intensity),
                                   vertexColor(upper, right.intensity),
                                   vertexColor(lower, right.intensity),
                                   vertexColor(lower, left.intensity));
    }
  };

  draw.PushClipRect(canvas.origin,
                    canvas.position(width, glowY(glow.back().position)), true);
  band(0, coreHeight, core, core);
  float top = coreHeight;
  auto upper = core;
  for (const auto &stop : glow.subspan<1>()) {
    const float bottom = glowY(stop.position);
    band(top, bottom, upper, stop.color);
    top = bottom;
    upper = stop.color;
  }
  draw.PopClipRect();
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
  return "教程完成，音乐结束后返回";
}

} // namespace
void GameplayHud::load(Renderer &renderer) {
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
  const float progress = duration > 0
                             ? static_cast<float>(std::clamp(
                                   audioSeconds(st.nowBars, st.chart) / duration,
                                   0.0, 1.0))
                             : 0;
  const auto &pianoLine =
      st.layout.node("MapPlayer/Center/Region_Piano/_mp_region_line");
  const float footerTop = (540 - pianoLine.worldY) * 720 / 1080;
  const float footerCenter = (footerTop + 720) / 2;
  constexpr float footerMargin = 24;
  constexpr float rightEdge = 1280 - footerMargin;
  constexpr float statusSize = 20;
  constexpr float rowGap = 8;
  constexpr float modifierGap = 6;
  struct StatusLabel {
    std::string text;
    ImU32 color = 0;
    TextBounds bounds{};
  };
  const auto status = [](std::string text, ImU32 color) {
    const auto bounds = text.empty() ? TextBounds{}
                                    : textBounds(text, statusSize, ui::titleFont);
    return StatusLabel{std::move(text), color, bounds};
  };
  const auto &options = st.settings.gameOptions;
  constexpr auto autoColor = IM_COL32(255, 211, 112, 255);
  StatusLabel playMode;
  if (st.tutorial) {
    playMode = status("TUTORIAL", muted);
  } else if (st.replay) {
    playMode = status("REPLAY", autoColor);
  } else if (options.autoplay.mode != AutoMode::Off) {
    playMode = status(autoModeName(options.autoplay.mode), autoColor);
  }

  const auto judgeAccent =
      st.tutorial ? 0 : ui::judgeModeAccent(options.judgeMode);
  std::string modifiers;
  auto appendModifier = [&](std::string_view name) {
    if (!modifiers.empty()) {
      modifiers += " / ";
    }
    modifiers += name;
  };
  if (!st.tutorial) {
    if (options.mirror) {
      appendModifier("MIRROR");
    }
    if (options.narrow != NarrowMode::Off) {
      appendModifier("NARROW");
    }
  }
  if (!modifiers.empty() && judgeAccent) {
    modifiers += " /";
  }
  const std::array statusRows{
      std::array{std::move(playMode), StatusLabel{}},
      std::array{status(std::move(modifiers), white),
                 status(judgeAccent ? judgeModeName(options.judgeMode) : "",
                        judgeAccent)},
      std::array{status(std::format("SPEED {:.2f}x", st.settings.scrollSpeed),
                        white),
                 StatusLabel{}},
  };
  float statusHeight = 0;
  float statusWidth = 0;
  for (const auto &[first, second] : statusRows) {
    const float rowHeight =
        std::max(first.bounds.height(), second.bounds.height());
    if (rowHeight > 0) {
      statusHeight += (statusHeight > 0 ? rowGap : 0) + rowHeight;
      const float gap =
          first.text.empty() || second.text.empty() ? 0 : modifierGap;
      statusWidth = std::max(statusWidth, first.bounds.width() + gap +
                                              second.bounds.width());
    }
  }

  const float titleWidth =
      ImGui::GetFont()
          ->CalcTextSizeA(ui::unit(28), FLT_MAX, 0, st.chart.songName.c_str())
          .x;
  const float maxTitleWidth =
      std::min(950.f, rightEdge - statusWidth - 2 * footerMargin);
  const float titleSize =
      28 * std::min(1.f, ui::unit(maxTitleWidth) / titleWidth);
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
  label(draw, footerMargin, infoTop - titleBounds.top, titleSize, white,
        st.chart.songName, nullptr);
  label(draw, footerMargin,
        infoTop + titleBounds.height() + 10 - difficultyBounds.top, 18,
        st.tutorial ? muted : ui::difficultyColor(st.chart.difficulty), difficulty,
        ui::titleFont);

  float statusY = footerCenter - statusHeight / 2;
  for (const auto &[first, second] : statusRows) {
    const float rowHeight =
        std::max(first.bounds.height(), second.bounds.height());
    if (rowHeight == 0) {
      continue;
    }
    const float center = statusY + rowHeight / 2;
    const auto drawStatus = [&](const StatusLabel &item, float edge) {
      if (!item.text.empty()) {
        label(draw, edge - item.bounds.right,
              center - (item.bounds.top + item.bounds.bottom) / 2,
              statusSize, item.color, item.text, ui::titleFont);
      }
    };
    drawStatus(second, rightEdge);
    drawStatus(first, second.text.empty()
                          ? rightEdge
                          : rightEdge - second.bounds.width() - modifierGap);
    statusY += rowHeight + rowGap;
  }
  const float pauseOpacity =
      pauseProgress_ * pauseProgress_ * (3 - 2 * pauseProgress_);
  if (interactive) {
    draw.AddRectFilled(canvas.origin, canvas.position(1280, 720),
                       IM_COL32(0, 0, 0, static_cast<int>(145 * pauseOpacity)));
  }
  const float pianoLineHeight =
      pianoLine.sprite.value().size.y * pianoLine.scaleY * 720 / 1080;
  drawSongProgress(draw, canvas, progress, pianoLineHeight);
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
