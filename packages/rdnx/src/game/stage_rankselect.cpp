#include <algorithm>
#include <format>

#include <dnx/app.h>
#include <dnx/gameplay_hud.h>
#include <dnx/print.h>
#include <dnx/resources.h>
#include <dnx/selection_screen.h>

namespace dnx {
std::optional<std::pair<int, int>>
App::resolveRankStage(const RankStageRef &ref) const {
  const auto &library = state_.library;
  const auto song = std::ranges::find_if(library.songs, [&](const auto &entry) {
    return entry.id == ref.songId && entry.packageIndex &&
           library.packages[*entry.packageIndex].id == ref.packageId;
  });
  if (song != library.songs.end()) {
    const auto chart =
        std::ranges::find(song->charts, ref.chartId, &ChartRef::mapId);
    if (chart != song->charts.end() && !chart->media.audio.empty() &&
        resources().exists(library.resolve(*song, chart->file)) &&
        resources().exists(library.resolve(*song, chart->media.audio))) {
      return std::pair{static_cast<int>(song - library.songs.begin()),
                       static_cast<int>(chart - song->charts.begin())};
    }
  }
  return std::nullopt;
}

void App::playRankPreview() {
  const auto &ranks = state_.library.ranks;
  const auto path = selectedRank_ < ranks.size() ? ranks[selectedRank_].preview
                                                 : ResourceId{};
  if (path == rankPreview_ && !path.empty()) {
    return;
  }
  rankPreview_ = path;
  state_.audio.playPreview(path, ui::Transition::scene.fadeIn);
}

std::string App::rankKey() const {
  const auto &rank = state_.library.ranks.at(selectedRank_);
  return state_.library.packages[rank.packageIndex].id + "/" + rank.id;
}

void App::startRank(bool replay) {
  if (screens_.active() || selectedRank_ >= state_.library.ranks.size()) {
    return;
  }

  if (state_.library.ranks[selectedRank_].stages.empty()) {
    return;
  }

  std::vector<std::pair<int, int>> stages;

  for (const auto &ref : state_.library.ranks[selectedRank_].stages) {
    const auto stage = resolveRankStage(ref);
    if (!stage) {
      return;
    }
    stages.push_back(*stage);
  }

  if (replay && (!rankBest_ || rankBest_->stages.size() != stages.size())) {
    dnx::println(stderr, "rank replay does not match the stages: {}",
                 rankKey());
    return;
  }

  replayingRank_ = replay;
  rankStages_ = std::move(stages);
  state_.replay.reset();
  state_.rankOptions = GameOptions{.bleed = true,
                                   .characterHealth = false,
                                   .backgroundDisplay = rankBackground_,
                                   .autoplay = {AutoMode::Off}};
  retryResult();
}

void App::refreshRanks() {
  const auto &library = state_.library;
  const auto tr = state_.settings.texts();
  ui::SelectionList list;
  list.empty = tr(TextId::RankNoEntries);
  list.filters.push_back({tr(TextId::AllSongs)});
  rankRows_.clear();
  rankPackages_.clear();

  for (std::size_t i = 0; i < library.ranks.size(); ++i) {
    const auto &rank = library.ranks[i];
    if (std::ranges::find(rankPackages_, rank.packageIndex) ==
        rankPackages_.end()) {
      rankPackages_.push_back(rank.packageIndex);
    }
    if (rankPackage_ && rank.packageIndex != *rankPackage_) {
      continue;
    }
    if (selectedRank_ == i) {
      list.selected = rankRows_.size();
    }
    rankRows_.push_back(i);
    const auto level = rank.level < 0 ? "" : std::format("Lv. {}", rank.level);
    list.rows.push_back(
        {.title = rank.name, .subtitle = level, .cover = rank.cover.path()});
  }

  for (auto index : rankPackages_) {
    if (rankPackage_ == index) {
      list.filterIndex = list.filters.size();
    }
    list.filters.push_back({library.packages[index].name});
    list.filters.back().deletable = !library.packages[index].builtIn;
  }

  list.filter = list.filters[list.filterIndex].title;
  list.count = tr.format(TextId::RankCount, rankRows_.size());
  list.importLabel = tr(TextId::ImportMusic);
  selection_->page.setList(std::move(list));
  updateRankDetail();
}

void App::updateRankDetail() {
  const auto &library = state_.library;
  const auto tr = state_.settings.texts();

  if (selectedRank_ >= library.ranks.size()) {
    ui::SelectionDetail detail;
    detail.available = false;
    detail.start = tr(TextId::RankStart);
    selection_->page.setDetail(std::move(detail));
    return;
  }

  const auto &rank = library.ranks[selectedRank_];
  const auto key = rankKey();

  if (rankScoreKey_ != key) {
    rankScoreKey_ = key;
    rankBest_.reset();
    try {
      rankBest_ = rankReplayScore(replayDatabase(), key);
    } catch (const std::exception &error) {
      dnx::println(stderr, "read rank best score: {}", error.what());
    }
  }

  if (rankCharts_.empty()) {
    for (const auto &stage : rank.stages) {
      rankCharts_.push_back(resolveRankStage(stage));
    }
  }

  ui::SelectionDetail detail;
  detail.key = selectedRank_;
  detail.title = rank.name;
  detail.author = library.packages[rank.packageIndex].name;

  if (rank.level >= 0) {
    detail.metadata = std::format("Lv. {}", rank.level);
  }

  detail.chart = selectedRankStage_;
  detail.start = tr(TextId::RankStart);
  detail.available = !rank.stages.empty();
  bool hasBga = false;

  for (std::size_t i = 0; i < rank.stages.size(); ++i) {
    const auto &stage = rankCharts_[i];
    if (!stage) {
      const auto &ref = rank.stages[i];
      const auto missing =
          std::format("{:02}   {} · {}/{}/{}", i + 1, tr(TextId::RankMissing),
                      ref.packageId, ref.songId, ref.chartId);
      detail.charts.push_back({missing, {}, {}, false, ui::Style{}.warning});
      detail.available = false;
      continue;
    }
    const auto &song = library.songs[stage->first];
    const auto &chart = song.charts[stage->second];
    hasBga |= chart.media.bga.has_value();
    const auto title = std::format("{:02}   {}", i + 1, song.name);
    const auto difficulty = std::format(
        "{} {}", difficultyDisplayName(chart.difficulty, tr), chart.level);
    detail.charts.push_back(
        {title, {}, difficulty, true, difficultyTint(chart.difficulty)});
  }

  const GameOptions options{.bleed = true,
                            .characterHealth = false,
                            .backgroundDisplay = rankBackground_,
                            .autoplay = {AutoMode::Off}};
  selection_->options(detail, options, hasBga, tr);

  const ReplayScore *score = nullptr;
  std::vector<ReplaySummary> replays;

  if (rankBest_) {
    score = &rankBest_->total;
    if (selectedRankStage_) {
      const auto i = *selectedRankStage_;
      score =
          i < rankBest_->stages.size() ? &rankBest_->stages[i].score : nullptr;
    }
    replays.push_back(
        {.playedAt = rankBest_->playedAt, .result = rankBest_->total});
  }

  ThemeLoader loader(state_.render, state_.theme());

  if (score) {
    selection_->score(detail, loader, tr, *score, JudgeMode::Default);
  }

  selection_->replays(detail, loader, tr, replays);
  selection_->page.setDetail(std::move(detail));
}

void App::handleRank(ui::SelectionEvent event) {
  using Action = ui::SelectionAction;
  const auto index = event.index;

  switch (event.action) {
  case Action::Filter:
    rankPackage_.reset();
    if (index > 0) {
      rankPackage_ = rankPackages_.at(index - 1);
      const auto &ranks = state_.library.ranks;
      if (ranks[selectedRank_].packageIndex != *rankPackage_) {
        const auto first =
            std::ranges::find(ranks, *rankPackage_, &RankEntry::packageIndex);
        selectedRank_ = first - ranks.begin();
        selectedRankStage_.reset();
        rankCharts_.clear();
        playRankPreview();
      }
    }
    refreshRanks();
    return;
  case Action::Import:
    openMusicImport();
    return;
  case Action::Remove:
    if (index > 0 && index - 1 < rankPackages_.size()) {
      const auto package = rankPackages_.at(index - 1);
      if (package < state_.library.packages.size()) {
        requestDeleteMusic(state_.library.packages[package].id);
      }
    }
    return;
  case Action::Select:
    if (selectedRank_ != rankRows_.at(index)) {
      selectedRank_ = rankRows_[index];
      rankCharts_.clear();
      selection_->page.select(index);
      playRankPreview();
    }
    selectedRankStage_.reset();
    break;
  case Action::Stage:
    if (selectedRankStage_ == index) {
      selectedRankStage_.reset();
    } else if (rankCharts_.at(index)) {
      selectedRankStage_ = index;
    }
    break;
  case Action::Option: {
    GameOptions options{.backgroundDisplay = rankBackground_,
                        .autoplay = {AutoMode::Off}};
    selection_->cycle(options, index);
    rankBackground_ = options.backgroundDisplay;
    break;
  }
  case Action::Play:
  case Action::Replay:
    startRank(event.action == Action::Replay);
    return;
  default:
    return;
  }

  updateRankDetail();
}
} // namespace dnx
