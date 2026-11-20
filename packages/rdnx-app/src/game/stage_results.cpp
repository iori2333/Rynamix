#include "dnx/stage_results.h"
#include "dnx/app_state.h"
#include "dnx/json.h"
#include "dnx/resources.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <format>

namespace dnx {
namespace {
constexpr auto white = IM_COL32(237, 247, 251, 255);
constexpr auto muted = IM_COL32(151, 178, 192, 255);
constexpr auto cyan = IM_COL32(149, 237, 239, 255);
void rightLabel(ImDrawList &draw, float edge, float y, float size, ImU32 color,
                const std::string &value, ImFont *font = nullptr) {
  const auto bounds = ui::textBounds(value, size, font);
  draw.AddText(font ? font : ImGui::GetFont(), ui::unit(size),
               ui::position(edge - bounds.right, y), color, value.c_str());
}
void label(ImDrawList &draw, float x, float y, float size, ImU32 color,
           const std::string &value, ImFont *font = nullptr) {
  draw.AddText(font ? font : ImGui::GetFont(), ui::unit(size),
               ui::position(x, y), color, value.c_str());
}
float centeredTop(const std::string &value, float size, float center,
                  ImFont *font = nullptr) {
  const auto bounds = ui::textBounds(value, size, font);
  return center - (bounds.top + bounds.bottom) / 2;
}
bool action(const char *id, const char *title, ui::Icon icon, float x,
            float width, bool primary) {
  const float height = ui::target(62);
  ImGui::SetCursorPos({ui::unit(x), ui::unit(684) - height});
  return ui::actionButton(id, title, icon, {ui::unit(width), height}, primary, 22);
}
} // namespace
void ResultsStage::enter(AppState &st, const Score &score, bool failed) {
  failed_ = failed;
  score_ = score;
  elapsed_ = 0;
  grade_ = st.render.loadImage(gameAssets / "images/hud" /
                               std::format("grade_{}.png", score.grade()));
  light_ = st.render.loadImage(gameAssets / "images/hud" / "grade_light.png");
  const auto profiles =
      readJson(gameAssets / "data/hud" / "grade_effects.json");
  glow_ = ParticleProfile::read(profiles.at(std::string(1, score.grade())));
  st.playing = false;
  if (failed_) {
    st.audio.unload();
  } else {
    st.audio.load(gameAssets / "audio" / "result.ogg");
    st.audio.setRate(1);
    st.audio.play(true, .65);
  }
}
void ResultsStage::update(double dt) { elapsed_ += dt; }
ResultAction ResultsStage::draw(AppState &st) const {
  auto &r = st.render;
  // Sharedassets2 GradeLight: prewarmed continuous emission, original additive
  // material.
  SDL_SetTextureBlendMode(light_.tex, SDL_BLENDMODE_ADD);
  const double time = elapsed_ + glow_.maxLife;
  const int last = static_cast<int>(std::floor(time * glow_.emission));
  const int first = std::max(
      0, static_cast<int>(std::floor((time - glow_.maxLife) * glow_.emission)));
  for (int i = first; i <= last; ++i) {
    glow_.draw(r, light_, static_cast<float>(time - i / glow_.emission),
               static_cast<unsigned>(i + 17), {-465, 15}, {.8f, .8f}, .8f);
  }
  r.drawTexture(grade_, 150, 192, 360, 360);

  ImGui::SetNextWindowPos(ui::safeOrigin);
  ImGui::SetNextWindowSize(ui::safeSize);
  ImGui::SetNextWindowScroll({0, 0});
  ImGui::Begin("##results", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  auto &draw = *ImGui::GetWindowDrawList();
  std::string autoStatus;
  if (st.developmentResult) {
    autoStatus = "DEV PREVIEW";
  } else if (st.settings.gameOptions.autoplay.mode != AutoMode::Off) {
    autoStatus = autoModeName(st.settings.gameOptions.autoplay.mode);
  }
  constexpr float headerCenter = 56;
  label(draw, 72, centeredTop("演奏结算", 24, headerCenter), 24, white,
        "演奏结算");
  if (!autoStatus.empty()) {
    rightLabel(draw, 1208, centeredTop(autoStatus, 16, headerCenter), 16,
               IM_COL32(255, 220, 145, 255), autoStatus);
  }
  draw.AddLine(ui::position(72, 88), ui::position(1208, 88),
               IM_COL32(204, 235, 247, 45));
  const auto &song = st.library.songs[st.currentSong];
  const float titleWidth =
      ImGui::GetFont()
          ->CalcTextSizeA(ui::unit(36), FLT_MAX, 0, song.name.c_str())
          .x;
  label(draw, 72, 116, 36 * std::min(1.f, ui::unit(860) / titleWidth), white,
        song.name, nullptr);
  label(draw, 74, 164, 18, muted, song.author, nullptr);
  rightLabel(draw, 1208, 131, 22, ui::difficultyColor(st.chart.difficulty),
             std::format("{} {}", difficultyDisplayName(st.chart.difficulty),
                         st.chart.level),
             ui::titleFont);

  const bool ap = score_.total > 0 && score_.perfect == score_.total;
  const bool fc = score_.total > 0 && score_.miss == 0 &&
                  score_.perfect + score_.good == score_.total;
  const char *status = failed_ ? "FAILED"
                       : ap    ? "ALL PERFECT"
                       : fc    ? "FULL COMBO"
                               : "CLEARED";
  const auto statusColor = failed_ ? IM_COL32(255, 120, 141, 255)
                           : ap    ? IM_COL32(255, 220, 145, 255)
                           : fc    ? IM_COL32(153, 242, 203, 255)
                                   : muted;
  const float statusSize = (ap || failed_) ? 36.f : 24.f;
  const auto statusBounds = ui::textBounds(status, statusSize, ui::titleFont);
  label(draw, 330 - (statusBounds.left + statusBounds.right) / 2, 508,
        statusSize, statusColor, status, ui::titleFont);

  draw.AddRectFilled(ui::position(620, 242), ui::position(1208, 572),
                     IM_COL32(7, 16, 27, 145), ui::unit(6));
  const auto scoreText = std::to_string(score_.value());
  label(draw, 652, 260, 15, white, "SCORE", ui::titleFont);
  const auto scoreBounds = ui::textBounds(scoreText, 82, ui::titleFont);
  const float scoreY = 320 - (scoreBounds.top + scoreBounds.bottom) / 2;
  draw.AddRectFilled(ui::position(620, 320 - scoreBounds.height() / 2),
                     ui::position(624, 320 + scoreBounds.height() / 2), cyan);
  label(draw, 650, scoreY, 82, white, scoreText, ui::titleFont);
  const std::array counts{score_.perfect, score_.good, score_.miss};
  const std::array names{"PERFECT", "GOOD", "MISS"};
  const std::array colors{IM_COL32(255, 221, 153, 255),
                          IM_COL32(143, 237, 172, 255),
                          IM_COL32(255, 133, 150, 255)};
  for (std::size_t i = 0; i < counts.size(); ++i) {
    const float x = 652 + static_cast<float>(i) * 184;
    label(draw, x, 394, 15, colors[i], names[i], ui::titleFont);
    label(draw, x, 410, 35, white, std::to_string(counts[i]), ui::titleFont);
  }
  draw.AddLine(ui::position(652, 488), ui::position(1176, 488),
               IM_COL32(204, 235, 247, 35));
  label(draw, 652, 520, 16, muted, "COMBO", ui::titleFont);
  label(draw, 800, 507, 32, white, std::to_string(score_.comboPeak),
        ui::titleFont);
  const auto comboText = std::to_string(score_.comboPeak);
  const auto comboBounds = ui::textBounds(comboText, 32, ui::titleFont);
  label(draw, 800 + comboBounds.right + 12, 522, 14, muted,
        std::format("/ {}", score_.total), ui::titleFont);

  std::string options;
  auto appendMode = [&](std::string_view name) {
    if (!options.empty()) {
      options += "   /   ";
    }
    options += name;
  };
  if (st.settings.gameOptions.mirror) {
    appendMode("MIRROR");
  }
  if (st.settings.gameOptions.narrow != NarrowMode::Off) {
    appendMode(
        std::format("NARROW {}", narrowName(st.settings.gameOptions.narrow)));
  }
  if (st.settings.gameOptions.bleed) {
    appendMode("BLEED");
  }
  if (!options.empty()) {
    label(draw, 72, 640, 16, muted, options, ui::titleFont);
  }
  ResultAction result = ResultAction::None;
  if (action("##retry", "再来一次", ui::Icon::Retry, 808, 188, false)) {
    result = ResultAction::Retry;
  }
  if (action("##library", "继续", ui::Icon::Forward, 1012, 196, true)) {
    result = ResultAction::Library;
  }
  ImGui::End();
  return result;
}
} // namespace dnx
