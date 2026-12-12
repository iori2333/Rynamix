#include "dnx/stage_results.h"
#include "dnx/app_state.h"
#include "dnx/stage_songselect.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <cfloat>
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
  return ui::textBounds(value, size, font).centeredY(center);
}
bool action(const char *id, const char *title, ui::Icon icon, float x,
            float width, bool primary) {
  const float height = ui::target(93);
  ImGui::SetCursorPos({ui::unit(x), ui::unit(1026) - height});
  return ui::actionButton(id, title, icon, {ui::unit(width), height}, primary,
                          33);
}
} // namespace
void ResultsStage::enter(AppState &st, const Score &score, bool failed) {
  rank_ = nullptr;
  stageScores_.clear();
  selectedStage_.reset();
  failed_ = failed;
  score_ = score;
  points_ = score.value();
  prepare(st, score.grade());
}

void ResultsStage::enterRank(AppState &st, const RankEntry &rank,
                             std::span<const Score> stages, bool failed) {
  rank_ = &rank;
  failed_ = failed;
  score_ = {};
  points_ = 0;
  selectedStage_.reset();
  stageScores_.assign(stages.begin(), stages.end());
  for (const auto &stage : stages) {
    points_ += stage.value();
    score_.perfect += stage.perfect;
    score_.good += stage.good;
    score_.miss += stage.miss;
    score_.total += stage.total;
    score_.comboPeak = std::max(score_.comboPeak, stage.comboPeak);
  }
  const auto average = points_ / static_cast<std::int64_t>(rank.stages.size());
  overallGrade_ = Score::gradeForValue(static_cast<int>(average));
  prepare(st, overallGrade_);
}

void ResultsStage::prepare(AppState &st, Grade grade) {
  elapsed_ = 0;
  grade_.load(st.render, st.theme(), grade);
  st.playing = false;
  if (failed_) {
    st.audio.unload();
    return;
  }
  const bool highGrade = grade == Grade::S || grade == Grade::X ||
                         grade == Grade::Y || grade == Grade::O;
  const auto music = rank_ ? (highGrade ? "rank_pass.ogg"
                                        : "rank_fail.ogg")
                          : "result.ogg";
  st.audio.load(gameAssets / "audio" / music);
  st.audio.setRate(1);
  st.audio.play(true, .65);
}
void ResultsStage::update(double dt) { elapsed_ += dt; }

const SongEntry *ResultsStage::rankStageSong(const AppState &st,
                                             std::size_t index) const {
  const auto &ref = rank_->stages[index];
  const auto song =
      std::ranges::find_if(st.library.songs, [&](const auto &entry) {
        return entry.id == ref.songId && entry.packageIndex &&
               st.library.packages[*entry.packageIndex].id == ref.packageId;
      });
  return song == st.library.songs.end() ? nullptr : &*song;
}

ResourceId ResultsStage::rankCover(const AppState &st) const {
  if (!rank_) {
    return {};
  }
  if (selectedStage_) {
    if (const auto *song = rankStageSong(st, *selectedStage_)) {
      const auto &ref = rank_->stages[*selectedStage_];
      const auto chart =
          std::ranges::find(song->charts, ref.chartId, &ChartRef::mapId);
      if (chart != song->charts.end() && !chart->media.cover.empty()) {
        return st.library.resolve(*song, chart->media.cover);
      }
    }
  }
  return rank_->cover;
}

void ResultsStage::drawRankStageSelector(AppState &st) {
  const auto tr = st.settings.texts();
  const float size = ui::target(57);
  ImGui::SetCursorPos({ui::unit(1776) - size, ui::unit(376.5f)});
  if (ui::iconButton("##rankStageScores", ui::Icon::Sort, {size, size})) {
    ImGui::OpenPopup("##rankResultStage");
  }
  const auto edge = ImGui::GetItemRectMax();
  ImGui::SetNextWindowPos({edge.x, edge.y + ui::unit(9)}, ImGuiCond_Appearing,
                          {1, 0});
  ImGui::SetNextWindowSizeConstraints(ui::size(483, 0), ui::size(483, 472.5f));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, {.025f, .055f, .085f, .98f});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(18, 15));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 9));
  const bool opened = ImGui::BeginPopup("##rankResultStage");
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  if (!opened) {
    return;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 9));
  ImGui::PushFont(nullptr, 24);
  const auto select = [&](std::optional<std::size_t> stage) {
    if (selectedStage_ != stage) {
      selectedStage_ = stage;
      elapsed_ = 0;
    }
  };
  ImGui::PushID(-1);
  if (selectUi::filterChoice(tr(TextId::RankSummary), !selectedStage_)) {
    select(std::nullopt);
  }
  ImGui::PopID();
  for (std::size_t i = 0; i < rank_->stages.size(); ++i) {
    ImGui::PushID(static_cast<int>(i));
    const auto *song = rankStageSong(st, i);
    const auto &name = song ? song->name : rank_->stages[i].songId;
    if (selectUi::filterChoice(name.c_str(), selectedStage_ == i)) {
      select(i);
    }
    ImGui::PopID();
  }
  selectUi::endFilter();
}

ResultAction ResultsStage::draw(AppState &st) {
  ImGui::SetNextWindowPos(ui::canvasOrigin);
  ImGui::SetNextWindowSize(ui::canvasSize);
  ImGui::SetNextWindowScroll({0, 0});
  ImGui::Begin("##results", nullptr,
               ui::pageFlags | ImGuiWindowFlags_NoScrollbar |
                   ImGuiWindowFlags_NoScrollWithMouse);
  auto &draw = *ImGui::GetWindowDrawList();
  draw.AddRectFilled(ui::position(930, 363), ui::position(1812, 858),
                     IM_COL32(7, 16, 27, 145), ui::unit(9));
  if (rank_) {
    drawRankStageSelector(st);
  }
  const bool overall = !selectedStage_;
  const auto *score = overall ? &score_
                      : *selectedStage_ < stageScores_.size()
                          ? &stageScores_[*selectedStage_]
                          : nullptr;
  const bool failed =
      failed_ && (overall || *selectedStage_ + 1 == stageScores_.size());
  if (score) {
    grade_.load(st.render, st.theme(),
                rank_ && overall ? overallGrade_ : score->grade());
    grade_.draw(st.render, {495, 558}, 540, elapsed_);
  }
  const auto tr = st.settings.texts();
  constexpr float headerCenter = 84;
  const auto title = tr(TextId::Results);
  label(draw, 108, centeredTop(title, 36, headerCenter), 36, white, title);
  draw.AddLine(ui::position(108, 132), ui::position(1812, 132),
               IM_COL32(204, 235, 247, 45));
  const auto &name =
      rank_ ? rank_->name : st.library.songs[st.currentSong].name;
  auto subtitle = rank_ ? st.library.packages[rank_->packageIndex].name
                        : st.library.songs[st.currentSong].author;
  if (selectedStage_) {
    const auto *song = rankStageSong(st, *selectedStage_);
    subtitle +=
        " · " + (song ? song->name : rank_->stages[*selectedStage_].songId);
  }
  const float titleWidth =
      ImGui::GetFont()->CalcTextSizeA(ui::unit(54), FLT_MAX, 0, name.c_str()).x;
  label(draw, 108, 174, 54 * std::min(1.f, ui::unit(1290) / titleWidth), white,
        name, nullptr);
  label(draw, 111, 246, 27, muted, subtitle, nullptr);
  if (rank_ && rank_->level >= 0) {
    rightLabel(draw, 1812, 196.5f, 33, cyan,
               std::format("Rank {}", rank_->level), ui::titleFont);
  } else if (!rank_) {
    rightLabel(draw, 1812, 196.5f, 33, ui::difficultyColor(st.chart.difficulty),
               std::format("{} {}",
                           difficultyDisplayName(st.chart.difficulty, tr),
                           st.chart.level),
               ui::titleFont);
  }

  if (score) {
    const bool ap = score->total > 0 && score->perfect == score->total;
    const bool fc = score->total > 0 && score->miss == 0 &&
                    score->perfect + score->good == score->total;
    const char *status = tr(failed ? TextId::ResultFailed
                            : ap   ? TextId::ResultAllPerfect
                            : fc   ? TextId::ResultFullCombo
                                   : TextId::ResultCleared);
    const auto statusColor = failed ? IM_COL32(255, 120, 141, 255)
                             : ap   ? IM_COL32(255, 220, 145, 255)
                             : fc   ? IM_COL32(153, 242, 203, 255)
                                    : muted;
    const float statusSize = (ap || failed) ? 54.f : 36.f;
    const auto statusBounds = ui::textBounds(status, statusSize, ui::titleFont);
    label(draw, 495 - (statusBounds.left + statusBounds.right) / 2, 762,
          statusSize, statusColor, status, ui::titleFont);
  }

  const auto scoreText = !score    ? std::string("—")
                         : overall ? std::to_string(points_)
                                   : std::to_string(score->value());
  label(draw, 978, 390, 22.5f, white, tr(TextId::ResultScore), ui::titleFont);
  const auto scoreBounds = ui::textBounds(scoreText, 123, ui::titleFont);
  const float scoreY = 480 - (scoreBounds.top + scoreBounds.bottom) / 2;
  draw.AddRectFilled(ui::position(930, 480 - scoreBounds.height() / 2),
                     ui::position(936, 480 + scoreBounds.height() / 2), cyan);
  label(draw, 975, scoreY, 123, white, scoreText, ui::titleFont);
  const std::array counts = score ? std::array{std::to_string(score->perfect),
                                               std::to_string(score->good),
                                               std::to_string(score->miss)}
                                  : std::array<std::string, 3>{"—", "—", "—"};
  for (std::size_t i = 0; i < counts.size(); ++i) {
    const float x = 978 + static_cast<float>(i) * 276;
    const auto &judgment = ui::judgmentStyles[i];
    label(draw, x, 591, 22.5f, judgment.color, tr(judgment.label),
          ui::titleFont);
    label(draw, x, 615, 52.5f, white, counts[i], ui::titleFont);
  }
  draw.AddLine(ui::position(978, 732), ui::position(1764, 732),
               IM_COL32(204, 235, 247, 35));
  label(draw, 978, 780, 24, muted, tr(TextId::ResultCombo), ui::titleFont);
  const auto comboText =
      score ? std::to_string(score->comboPeak) : std::string("—");
  label(draw, 1200, 760.5f, 48, white, comboText, ui::titleFont);
  if (score) {
    const auto comboBounds = ui::textBounds(comboText, 48, ui::titleFont);
    label(draw, 1200 + comboBounds.right + 18, 783, 21, muted,
          std::format("/ {}", score->total), ui::titleFont);
  }

  ui::drawGameModeSummary(draw, st, 108, 975, ui::TextAlignment::Left);
  ResultAction result = ResultAction::None;
  if (action("##retry", tr(TextId::Retry), ui::Icon::Retry, 1212, 282, false)) {
    result = ResultAction::Retry;
  }
  if (action("##library", tr(TextId::Continue), ui::Icon::Forward, 1518, 294,
             true)) {
    result = ResultAction::Library;
  }
  ImGui::End();
  return result;
}
} // namespace dnx
