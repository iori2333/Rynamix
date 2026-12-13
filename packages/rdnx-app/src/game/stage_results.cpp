#include "dnx/stage_results.h"
#include "dnx/app_state.h"
#include "dnx/gameplay_hud.h"
#include "dnx/interface.h"
#include <algorithm>
#include <format>

namespace dnx {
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
  const auto tr = st.settings.texts();
  ui::ResultsLabels labels;
  labels.title = tr(TextId::Results);
  labels.score = tr(TextId::ResultScore);
  labels.combo = tr(TextId::ResultCombo);
  labels.retry = tr(TextId::Retry);
  labels.next = tr(TextId::Continue);
  labels.judgments = {tr(TextId::JudgmentPerfect), tr(TextId::JudgmentGood),
                      tr(TextId::JudgmentMiss)};
  labels.modes = gameModeSummary(st);
  if (rank_) {
    labels.name = rank_->name;
    if (rank_->level >= 0)
      labels.difficulty = {std::format("Rank {}", rank_->level),
                           ui::Style{}.accent};
    labels.stages.emplace_back(tr(TextId::RankSummary));
    for (std::size_t i = 0; i < rank_->stages.size(); ++i) {
      const auto *song = rankStageSong(st, i);
      labels.stages.push_back(song ? song->name : rank_->stages[i].songId);
    }
  } else {
    const auto &chart = st.session.chart();
    labels.name = st.library.songs[st.currentSong].name;
    labels.difficulty = {
        std::format("{} {}", difficultyDisplayName(chart.difficulty, tr),
                    chart.level),
        difficultyTint(chart.difficulty)};
  }
  page_.setLabels(std::move(labels));
  updateDetail(st);
  st.session.setPlaying(false);
  if (failed_) {
    st.audio.unload();
    return;
  }
  const bool highGrade = grade == Grade::S || grade == Grade::X ||
                         grade == Grade::Y || grade == Grade::O;
  const auto music =
      rank_ ? (highGrade ? "audio.music.rankPass" : "audio.music.rankFail")
            : "audio.music.result";
  st.audio.loadMusic(st.theme(), music);
  st.audio.setRate(1);
  st.audio.play(true, .65);
}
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

void ResultsStage::mount(ui::Context &context, Interface &interface) {
  context.mount(page_);
  context.setStyle(interface.resultsStyle());
  page_.setIcons(interface.menuIcon(ui::Icon::Retry, 60),
                 interface.menuIcon(ui::Icon::Forward, 60),
                 interface.menuIcon(ui::Icon::Sort, 80));
}

void ResultsStage::selectStage(AppState &state, std::size_t index) {
  if (!rank_ || index > rank_->stages.size())
    return;
  const auto next = index ? std::optional{index - 1} : std::nullopt;
  if (next == selectedStage_)
    return;
  selectedStage_ = next;
  updateDetail(state);
  elapsed_ = 0;
}

void ResultsStage::updateDetail(AppState &st) {
  const auto tr = st.settings.texts();
  const ui::Style style;
  const bool overall = !selectedStage_;
  const auto *score = overall ? &score_
                      : *selectedStage_ < stageScores_.size()
                          ? &stageScores_[*selectedStage_]
                          : nullptr;
  ui::ResultDetail view;
  view.subtitle = rank_ ? st.library.packages[rank_->packageIndex].name
                        : st.library.songs[st.currentSong].author;
  if (selectedStage_) {
    const auto *song = rankStageSong(st, *selectedStage_);
    view.subtitle +=
        " · " + (song ? song->name : rank_->stages[*selectedStage_].songId);
  }
  hasGrade_ = score != nullptr;
  if (!score) {
    view.score = view.combo = "—";
    view.counts.fill("—");
  } else {
    grade_.load(st.render, st.theme(),
                rank_ && overall ? overallGrade_ : score->grade());
    view.score = std::to_string(overall ? points_ : score->value());
    view.counts = {std::to_string(score->perfect), std::to_string(score->good),
                   std::to_string(score->miss)};
    view.combo = std::to_string(score->comboPeak);
    view.total = std::format("/ {}", score->total);
    if (failed_ && (overall || *selectedStage_ + 1 == stageScores_.size())) {
      view.status = {tr(TextId::ResultFailed), style.warning};
      view.statusSize = ui::TextSize::Title;
    } else if (score->total > 0 && score->perfect == score->total) {
      view.status = {tr(TextId::ResultAllPerfect), style.gold};
      view.statusSize = ui::TextSize::Title;
    } else if (score->total > 0 && score->miss == 0 &&
               score->perfect + score->good == score->total) {
      view.status = {tr(TextId::ResultFullCombo), style.success};
    } else {
      view.status = {tr(TextId::ResultCleared), style.muted};
    }
  }
  page_.setDetail(std::move(view));
}

void ResultsStage::drawGrade(AppState &state, float opacity) const {
  if (!hasGrade_)
    return;
  const auto box = page_.gradeBounds();
  grade_.draw(state.render, {box.x + box.w / 2, box.y + box.h / 2}, box.w,
              elapsed_, opacity);
}
} // namespace dnx
