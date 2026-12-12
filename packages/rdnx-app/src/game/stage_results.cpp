#include "dnx/stage_results.h"
#include "dnx/app_state.h"
#include "dnx/stage_songselect.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <format>

namespace dnx {
namespace {
using ui::TextStyle;
using Face = TextStyle::Face;
namespace type = ui::type;
namespace ink = ui::ink;

constexpr TextStyle header{type::heading};
constexpr TextStyle songTitle{type::display};
constexpr TextStyle songInfo{type::caption, ink::muted};
constexpr TextStyle scoreLabel{type::caption, ink::primary, Face::Title};
constexpr TextStyle scoreValue{type::score, ink::primary, Face::Title};
constexpr TextStyle countValue{type::title, ink::primary, Face::Title};
constexpr TextStyle comboLabel{type::caption, ink::muted, Face::Title};

void rightLabel(ImDrawList &draw, float edge, float y, ImU32 color,
                std::string_view value) {
  const TextStyle style{type::body, color, Face::Title};
  style.draw(draw, edge - style.bounds(value).right, y, value);
}
bool action(const char *id, const char *title, ui::Icon icon, float x,
            float width, bool primary) {
  const float height = ui::target(93);
  ImGui::SetCursorPos({ui::unit(x), ui::unit(1026) - height});
  return ui::actionButton(id, title, icon, {ui::unit(width), height}, primary);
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
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(18, 15));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 9));
  const bool opened = ImGui::BeginPopup("##rankResultStage");
  ImGui::PopStyleVar(2);
  if (!opened) {
    return;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 9));
  ImGui::PushFont(nullptr, type::caption);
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
                     ui::surface::resultPanel, ui::unit(9));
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
  header.draw(draw, 108, header.bounds(title).centeredY(headerCenter), title);
  draw.AddLine(ui::position(108, 132), ui::position(1812, 132),
               ui::surface::divider);
  const auto &name =
      rank_ ? rank_->name : st.library.songs[st.currentSong].name;
  auto subtitle = rank_ ? st.library.packages[rank_->packageIndex].name
                        : st.library.songs[st.currentSong].author;
  if (selectedStage_) {
    const auto *song = rankStageSong(st, *selectedStage_);
    subtitle +=
        " · " + (song ? song->name : rank_->stages[*selectedStage_].songId);
  }
  songTitle.fit(name, 1290).draw(draw, 108, 174, name);
  songInfo.draw(draw, 111, 246, subtitle);
  if (rank_ && rank_->level >= 0) {
    rightLabel(draw, 1812, 196.5f, ink::accent,
               std::format("Rank {}", rank_->level));
  } else if (!rank_) {
    rightLabel(draw, 1812, 196.5f, ui::difficultyColor(st.chart.difficulty),
               std::format("{} {}",
                           difficultyDisplayName(st.chart.difficulty, tr),
                           st.chart.level));
  }

  if (score) {
    const bool ap = score->total > 0 && score->perfect == score->total;
    const bool fc = score->total > 0 && score->miss == 0 &&
                    score->perfect + score->good == score->total;
    struct Status {
      TextId text;
      TextStyle style;
    };
    constexpr Status failure{TextId::ResultFailed,
                             {type::title, ink::warning, Face::Title}};
    constexpr Status perfect{TextId::ResultAllPerfect,
                             {type::title, ink::gold, Face::Title}};
    constexpr Status fullCombo{TextId::ResultFullCombo,
                               {type::heading, ink::success, Face::Title}};
    constexpr Status cleared{TextId::ResultCleared,
                             {type::heading, ink::muted, Face::Title}};
    const auto &[id, style] = failed ? failure
                              : ap   ? perfect
                              : fc   ? fullCombo
                                     : cleared;
    const auto status = tr(id);
    const auto bounds = style.bounds(status);
    style.draw(draw, 495 - (bounds.left + bounds.right) / 2, 762, status);
  }

  const auto scoreText = !score    ? std::string("—")
                         : overall ? std::to_string(points_)
                                   : std::to_string(score->value());
  scoreLabel.draw(draw, 978, 390, tr(TextId::ResultScore));
  const auto scoreBounds = scoreValue.bounds(scoreText);
  const float scoreY = 480 - (scoreBounds.top + scoreBounds.bottom) / 2;
  draw.AddRectFilled(ui::position(930, 480 - scoreBounds.height() / 2),
                     ui::position(936, 480 + scoreBounds.height() / 2),
                     ink::accent);
  scoreValue.draw(draw, 975, scoreY, scoreText);
  const std::array counts = score ? std::array{std::to_string(score->perfect),
                                               std::to_string(score->good),
                                               std::to_string(score->miss)}
                                  : std::array<std::string, 3>{"—", "—", "—"};
  for (std::size_t i = 0; i < counts.size(); ++i) {
    const float x = 978 + static_cast<float>(i) * 276;
    const auto &judgment = ui::judgmentStyles[i];
    const TextStyle label{type::caption, judgment.color, Face::Title};
    label.draw(draw, x, 591, tr(judgment.label));
    countValue.draw(draw, x, 615, counts[i]);
  }
  draw.AddLine(ui::position(978, 732), ui::position(1764, 732),
               ui::surface::subtleDivider);
  comboLabel.draw(draw, 978, 780, tr(TextId::ResultCombo));
  const auto comboText =
      score ? std::to_string(score->comboPeak) : std::string("—");
  countValue.draw(draw, 1200, 760.5f, comboText);
  if (score) {
    const auto comboBounds = countValue.bounds(comboText);
    comboLabel.draw(draw, 1200 + comboBounds.right + 18, 783,
                    std::format("/ {}", score->total));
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
