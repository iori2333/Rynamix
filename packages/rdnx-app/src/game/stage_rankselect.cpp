#include "dnx/app.h"
#include "dnx/print.h"
#include "dnx/resources.h"
#include "dnx/stage_songselect.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"

#include <algorithm>

namespace dnx {
void App::toggleRankSelect() {
  if (stage_ == Stage::SongSelect || stage_ == Stage::RankSelect) {
    requestStage(stage_ == Stage::SongSelect ? Stage::RankSelect
                                             : Stage::SongSelect);
  }
}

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
  if (path.empty()) {
    state_.audio.unload();
    return;
  }
  try {
    state_.audio.load(path);
    state_.audio.setRate(1);
    state_.audio.play(true, SceneTransition::inDuration);
  } catch (const std::exception &error) {
    dnx::println(stderr, "load rank preview {}: {}", path.uri(), error.what());
    state_.audio.unload();
  }
}

std::string App::rankKey() const {
  const auto &rank = state_.library.ranks.at(selectedRank_);
  return state_.library.packages[rank.packageIndex].id + "/" + rank.id;
}

void App::startRank(bool replay) {
  if (transition_.active() || selectedRank_ >= state_.library.ranks.size()) {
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
    dnx::println(stderr, "rank replay does not match the stages: {}", rankKey());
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

void App::drawRankSelect() {
  auto &library = state_.library;
  const auto tr = state_.settings.texts();
  if (!selectUi::beginPage("##rankSelect", "##rankColumns", tr)) {
    return;
  }
  if (library.ranks.empty()) {
    ImGui::TextUnformatted(tr(TextId::RankNoEntries));
    selectUi::endPage();
    return;
  }
  ImGui::PushStyleColor(ImGuiCol_ChildBg, {0, 0, 0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ui::size(18, 18));
  ImGui::BeginChild("##collection", {0, ImGui::GetContentRegionAvail().y},
                    ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  const auto count =
      std::ranges::count_if(library.ranks, [&](const auto &rank) {
        return !rankPackage_ || rank.packageIndex == *rankPackage_;
      });
  const auto *label = rankPackage_
                          ? library.packages[*rankPackage_].name.c_str()
                          : tr(TextId::AllSongs);
  if (selectUi::beginFilter("##rankPackages", label,
                            tr.format(TextId::RankCount, count),
                            rankPackage_.has_value())) {
    ImGui::PushID(-1);
    if (selectUi::filterChoice(tr(TextId::AllSongs), !rankPackage_)) {
      rankPackage_.reset();
    }
    ImGui::PopID();
    for (std::size_t i = 0; i < library.packages.size(); ++i) {
      const auto first =
          std::ranges::find(library.ranks, i, &RankEntry::packageIndex);
      if (first == library.ranks.end()) {
        continue;
      }
      ImGui::PushID(static_cast<int>(i));
      if (selectUi::filterChoice(library.packages[i].name.c_str(),
                                 rankPackage_ == i)) {
        rankPackage_ = i;
        if (library.ranks[selectedRank_].packageIndex != i) {
          selectedRank_ =
              static_cast<std::size_t>(first - library.ranks.begin());
          selectedRankStage_.reset();
          playRankPreview();
        }
      }
      ImGui::PopID();
    }
    selectUi::endFilter();
  }
  ImGui::BeginChild("##rankRows", {0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ui::size(0, 8));
  for (std::size_t i = 0; i < library.ranks.size(); ++i) {
    const auto &rank = library.ranks[i];
    if (rankPackage_ && rank.packageIndex != *rankPackage_) {
      continue;
    }
    ImGui::PushID(static_cast<int>(i));
    const auto pos = ImGui::GetCursorScreenPos();
    const float height = ui::target(74);
    const float width = ImGui::GetContentRegionAvail().x;
    if (ImGui::InvisibleButton("##rank", {width, height})) {
      selectedRank_ = i;
      selectedRankStage_.reset();
      playRankPreview();
    }
    auto &draw = *ImGui::GetWindowDrawList();
    const ImVec2 end{pos.x + width, pos.y + height};
    ui::selectionSurface(draw, pos, end, IM_COL32(146, 236, 235, 255),
                         selectedRank_ == i, ImGui::IsItemHovered());
    draw.PushClipRect(pos, end, true);
    if (!rank.cover.empty() && resources().exists(rank.cover)) {
      const auto texture = state_.render.loadImage(rank.cover);
      draw.AddImage(ImTextureRef{reinterpret_cast<ImTextureID>(texture.tex)},
                    {pos.x + ui::unit(8), pos.y + ui::unit(9)},
                    {pos.x + ui::unit(96), pos.y + ui::unit(59)});
    }
    draw.AddText(ImGui::GetFont(), ui::unit(20),
                 {pos.x + ui::unit(108), pos.y + ui::unit(10)},
                 IM_COL32(238, 244, 249, 255), rank.name.c_str());
    if (rank.level >= 0) {
      const auto level = std::format("Lv. {}", rank.level);
      draw.AddText(ImGui::GetFont(), ui::unit(15),
                   {pos.x + ui::unit(108), pos.y + ui::unit(37)},
                   IM_COL32(162, 180, 195, 255), level.c_str());
    }
    draw.PopClipRect();
    ImGui::PopID();
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::EndChild();
  ImGui::PopStyleColor();

  ImGui::TableNextColumn();
  const auto &rank = library.ranks[selectedRank_];
  ImGui::BeginChild("##preview", {0, ImGui::GetContentRegionAvail().y});
  const float height = ImGui::GetContentRegionAvail().y;
  const float playHeight = ui::target(60);
  const float footerY = height - playHeight - ui::unit(22);
  const float controlsHeight =
      std::max(1.f, footerY - ImGui::GetCursorPosY() - ui::unit(8));
  const bool mobile = ui::touchScale > 0;
  if (mobile) {
    ImGui::BeginChild("##chartOptions", {0, controlsHeight});
  }
  const float width = ImGui::GetContentRegionAvail().x - ui::unit(64);
  const float stagesHeight =
      std::min(ui::target(38) * rank.stages.size(), ui::unit(228));
  selectUi::drawInformation(
      rank.name, library.packages[rank.packageIndex].name,
      rank.level >= 0 ? std::format("Lv. {}", rank.level) : "", width,
      controlsHeight, stagesHeight + ui::target(54) + ui::unit(42));
  bool available = true;
  bool hasBga = false;
  ImGui::SetCursorPosX(ui::unit(32));
  ImGui::BeginChild("##rankStages", {width, stagesHeight});
  for (std::size_t i = 0; i < rank.stages.size(); ++i) {
    const auto &ref = rank.stages[i];
    const auto stage = resolveRankStage(ref);
    const auto pos = ImGui::GetCursorScreenPos();
    const ImVec2 size{ImGui::GetContentRegionAvail().x, ui::target(38)};
    const ImVec2 target{size.x, size.y - ImGui::GetStyle().ItemSpacing.y};
    ImGui::PushID(static_cast<int>(i));
    if (stage) {
      if (ImGui::InvisibleButton("##rankStage", target)) {
        if (selectedRankStage_ == i) {
          selectedRankStage_.reset();
        } else {
          selectedRankStage_ = i;
        }
      }
    } else {
      ImGui::Dummy(target);
    }
    auto &draw = *ImGui::GetWindowDrawList();
    const ImVec2 end{pos.x + size.x, pos.y + size.y - ui::unit(3)};
    ui::selectionSurface(draw, pos, end, IM_COL32(146, 236, 235, 255),
                         selectedRankStage_ == i, stage && ImGui::IsItemHovered());
    draw.PushClipRect(pos, end, true);
    if (stage) {
      const auto &song = library.songs[stage->first];
      const auto &chart = song.charts[stage->second];
      hasBga |= !chart.media.bga.empty();
      const auto difficulty = std::format(
          "{} {}", difficultyDisplayName(chart.difficulty, tr), chart.level);
      const auto difficultyBounds = ui::textBounds(difficulty, 20, ui::titleFont);
      const float center = (end.y - pos.y) / (2 * ui::unit(1));
      const float difficultyX = end.x - ui::unit(12 + difficultyBounds.right);
      draw.PushClipRect(pos, {difficultyX - ui::unit(12), end.y}, true);
      const auto title = std::format("{:02}   {}", i + 1, song.name);
      const auto titleBounds = ui::textBounds(title, 18);
      draw.AddText(ImGui::GetFont(), ui::unit(18),
                   {pos.x + ui::unit(12 - titleBounds.left),
                    pos.y + ui::unit(titleBounds.centeredY(center))},
                   IM_COL32(238, 244, 249, 255), title.c_str());
      draw.PopClipRect();
      const auto color = ui::difficultyColor(chart.difficulty);
      draw.AddText(ui::titleFont, ui::unit(20),
                   {difficultyX, pos.y + ui::unit(difficultyBounds.centeredY(center))},
                   color, difficulty.c_str());
    } else {
      available = false;
      const auto missing =
          std::format("{:02}   {} · {}/{}/{}", i + 1, tr(TextId::RankMissing),
                      ref.packageId, ref.songId, ref.chartId);
      ui::buttonContent(draw, pos, size, missing.c_str(), 15,
                        ui::optionWarningAccent);
    }
    draw.PopClipRect();
    ImGui::PopID();
  }
  ImGui::EndChild();
  ImGui::Dummy(ui::size(0, 10));
  ImGui::SetCursorPosX(ui::unit(32));
  GameOptions options;
  options.bleed = true;
  options.characterHealth = false;
  options.backgroundDisplay = rankBackground_;
  if (selectUi::drawGameOptions(options, width, hasBga, tr, true)) {
    rankBackground_ = options.backgroundDisplay;
  }
  if (mobile) {
    ImGui::EndChild();
  }

  const auto footer = selectUi::previewFooter(footerY, playHeight);
  if (const auto key = rankKey(); rankScoreKey_ != key) {
    rankScoreKey_ = key;
    rankBest_.reset();
    try {
      rankBest_ = rankReplayScore(replayDatabase(), key);
    } catch (const std::exception &error) {
      dnx::println(stderr, "read rank best score: {}", error.what());
    }
  }
  if (rankBest_) {
    const ReplayScore *score = &rankBest_->total;
    if (selectedRankStage_) {
      const auto i = *selectedRankStage_;
      score =
          i < rankBest_->stages.size() ? &rankBest_->stages[i].score : nullptr;
    }
    if (score) {
      selectUi::drawScoreCard(state_.render, footerY, playHeight,
                              footer.replayX - ui::unit(44), *score, tr,
                              JudgeMode::Default, rankReplayGrade_,
                              SDL_GetTicks() / 1000.0);
    }
  }
  const bool play =
      selectUi::drawFooter(footer, tr(TextId::RankStart), available);
  if (selectUi::beginReplayMenu(footer.popupAnchor)) {
    ImGui::TextUnformatted(tr(TextId::Replays));
    if (rankBest_) {
      const auto highScore =
          tr.format(TextId::ReplayHighScore, rankBest_->total.score);
      ImGui::TextDisabled("%s", highScore.c_str());
      const ReplaySummary summary{.playedAt = rankBest_->playedAt,
                                  .result = rankBest_->total};
      ImGui::BeginDisabled(!available);
      if (selectUi::replayEntry(summary, tr)) {
        startRank(true);
      }
      ImGui::EndDisabled();
    } else {
      ImGui::TextDisabled("%s", tr(TextId::RankNoReplays));
    }
    ImGui::EndPopup();
  }
  if (play) {
    startRank();
  }
  ImGui::EndChild();
  selectUi::endPage();
}

} // namespace dnx
