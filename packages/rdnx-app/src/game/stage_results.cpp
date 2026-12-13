#include "dnx/stage_results.h"
#include "dnx/app_state.h"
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

namespace page = ui::page;
constexpr float panelLeft = 930, panelHeight = 495;
constexpr float gradeX = 495;

constexpr TextStyle songTitle{type::display};
constexpr TextStyle songInfo{type::caption, ink::muted};
constexpr TextStyle scoreLabel{type::caption, ink::primary, Face::Title};
constexpr TextStyle scoreValue{type::score, ink::primary, Face::Title};
constexpr TextStyle countValue{type::title, ink::primary, Face::Title};
constexpr TextStyle comboLabel{type::caption, ink::muted, Face::Title};

void endFilter() {
  ImGui::PopFont();
  ImGui::PopStyleVar();
  ImGui::EndPopup();
}

bool filterChoice(const char *label, bool selected) {
  const auto row = ImGui::GetCursorScreenPos();
  const ImVec2 size{ImGui::GetContentRegionAvail().x, ui::target(57)};
  const bool pressed = ImGui::Selectable("##package", selected, 0, size);
  ui::buttonContent(*ImGui::GetWindowDrawList(), row, size, label,
                    ui::type::caption,
                    selected ? ui::ink::accent : ui::ink::primary);
  if (selected) {
    ImGui::SetItemDefaultFocus();
  }
  return pressed;
}

void rightLabel(ImDrawList &draw, float edge, float y, ImU32 color,
                std::string_view value) {
  const TextStyle style{type::body, color, Face::Title};
  style.draw(draw, edge - style.bounds(value).right, y, value);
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
  detail_.reset();
  shownStage_ = detail_.update(selectedStage_, 0);
  elapsed_ = 0;
  grade_.load(st.render, st.theme(), grade);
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
void ResultsStage::update(double dt) {
  // Even a slow cover or badge upload must leave an intermediate frame on
  // each side of the switch. Only the detail fade uses this time limit.
  constexpr float maxStep = ui::Fade::selection / 4;
  const auto stage = detail_.update(selectedStage_,
                                    std::min(static_cast<float>(dt), maxStep));
  if (shownStage_ != stage) {
    shownStage_ = stage;
    elapsed_ = 0;
  } else {
    elapsed_ += dt;
  }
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

void ResultsStage::drawRankStageSelector(AppState &st, float panelTop) {
  const auto tr = st.settings.texts();
  const float size = ui::target(57);
  const auto corner = ui::position(page::right - 36, panelTop + 13.5f);
  ImGui::SetCursorScreenPos({corner.x - size, corner.y});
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
  ImGui::PushID(-1);
  if (filterChoice(tr(TextId::RankSummary), !selectedStage_)) {
    selectedStage_.reset();
  }
  ImGui::PopID();
  for (std::size_t i = 0; i < rank_->stages.size(); ++i) {
    ImGui::PushID(static_cast<int>(i));
    const auto *song = rankStageSong(st, i);
    const auto &name = song ? song->name : rank_->stages[i].songId;
    if (filterChoice(name.c_str(), selectedStage_ == i)) {
      selectedStage_ = i;
    }
    ImGui::PopID();
  }
  endFilter();
}

ResultAction ResultsStage::draw(AppState &st) {
  const auto tr = st.settings.texts();
  ui::beginTitledPage("##results", tr(TextId::Results));
  auto &draw = *ImGui::GetWindowDrawList();
  // Center the grade and score between the song details and the action row.
  constexpr float subtitleY = page::bodyY + type::display + 12;
  constexpr float levelY = page::bodyY + 22.5f;
  constexpr float contentTop = subtitleY + type::caption + 18;
  const float footerHeight = ui::target(93) / ui::unit(1);
  const float footerTop = page::bottom - footerHeight;
  const float panelTop = (contentTop + footerTop - panelHeight) / 2;
  draw.AddRectFilled(ui::position(panelLeft, panelTop),
                     ui::position(page::right, panelTop + panelHeight),
                     ui::surface::resultPanel, ui::unit(9));
  if (rank_) {
    drawRankStageSelector(st, panelTop);
  }
  const float opacity = detail_.opacity();
  ImGui::PushStyleVar(ImGuiStyleVar_Alpha, opacity);
  const bool overall = !shownStage_;
  const auto *score = overall ? &score_
                      : *shownStage_ < stageScores_.size()
                          ? &stageScores_[*shownStage_]
                          : nullptr;
  const bool failed =
      failed_ && (overall || *shownStage_ + 1 == stageScores_.size());
  if (score) {
    grade_.load(st.render, st.theme(),
                rank_ && overall ? overallGrade_ : score->grade());
    grade_.draw(st.render, {gradeX, panelTop + 195}, 540, elapsed_, opacity);
  }
  const auto &name =
      rank_ ? rank_->name : st.library.songs[st.currentSong].name;
  auto subtitle = rank_ ? st.library.packages[rank_->packageIndex].name
                        : st.library.songs[st.currentSong].author;
  if (shownStage_) {
    const auto *song = rankStageSong(st, *shownStage_);
    subtitle +=
        " · " + (song ? song->name : rank_->stages[*shownStage_].songId);
  }
  songTitle.fit(name, 1290).draw(draw, page::left, page::bodyY, name);
  songInfo.draw(draw, page::left + 3, subtitleY, subtitle);
  if (rank_ && rank_->level >= 0) {
    rightLabel(draw, page::right, levelY, ink::accent,
               std::format("Rank {}", rank_->level));
  } else if (!rank_) {
    rightLabel(
        draw, page::right, levelY,
        ui::difficultyColor(st.session.chart().difficulty),
        std::format("{} {}",
                    difficultyDisplayName(st.session.chart().difficulty, tr),
                    st.session.chart().level));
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
    style.draw(draw, gradeX - (bounds.left + bounds.right) / 2, panelTop + 399,
               status);
  }

  const auto scoreText = !score    ? std::string("—")
                         : overall ? std::to_string(points_)
                                   : std::to_string(score->value());
  scoreLabel.draw(draw, panelLeft + 48, panelTop + 27, tr(TextId::ResultScore));
  const auto scoreBounds = scoreValue.bounds(scoreText);
  const float scoreCenter = panelTop + 117;
  const float scoreY = scoreCenter - (scoreBounds.top + scoreBounds.bottom) / 2;
  draw.AddRectFilled(
      ui::position(panelLeft, scoreCenter - scoreBounds.height() / 2),
      ui::position(panelLeft + 6, scoreCenter + scoreBounds.height() / 2),
      ImGui::GetColorU32(ink::accent));
  scoreValue.draw(draw, panelLeft + 45, scoreY, scoreText);
  const std::array counts = score ? std::array{std::to_string(score->perfect),
                                               std::to_string(score->good),
                                               std::to_string(score->miss)}
                                  : std::array<std::string, 3>{"—", "—", "—"};
  for (std::size_t i = 0; i < counts.size(); ++i) {
    const float x = panelLeft + 48 + static_cast<float>(i) * 276;
    const auto &judgment = ui::judgmentStyles[i];
    const TextStyle label{type::caption, judgment.color, Face::Title};
    label.draw(draw, x, panelTop + 228, tr(judgment.label));
    countValue.draw(draw, x, panelTop + 252, counts[i]);
  }
  draw.AddLine(ui::position(panelLeft + 48, panelTop + 369),
               ui::position(page::right - 48, panelTop + 369),
               ui::surface::subtleDivider);
  comboLabel.draw(draw, panelLeft + 48, panelTop + 417,
                  tr(TextId::ResultCombo));
  const auto comboText =
      score ? std::to_string(score->comboPeak) : std::string("—");
  const float comboX = panelLeft + 270;
  countValue.draw(draw, comboX, panelTop + 397.5f, comboText);
  if (score) {
    const auto comboBounds = countValue.bounds(comboText);
    comboLabel.draw(draw, comboX + comboBounds.right + 18, panelTop + 420,
                    std::format("/ {}", score->total));
  }

  ImGui::PopStyleVar();
  ui::drawGameModeSummary(draw, st, page::left, footerTop + footerHeight / 2,
                          ui::TextAlignment::Left);
  constexpr float retryWidth = 282, continueWidth = 294, gap = 24;
  constexpr float continueX = page::right - continueWidth;
  ResultAction result = ResultAction::None;
  ImGui::SetCursorScreenPos(
      ui::position(continueX - gap - retryWidth, footerTop));
  if (ui::actionButton("##retry", tr(TextId::Retry), ui::Icon::Retry,
                       ui::size(retryWidth, footerHeight), false)) {
    result = ResultAction::Retry;
  }
  ImGui::SetCursorScreenPos(ui::position(continueX, footerTop));
  if (ui::actionButton("##library", tr(TextId::Continue), ui::Icon::Forward,
                       ui::size(continueWidth, footerHeight), true)) {
    result = ResultAction::Library;
  }
  ImGui::End();
  return result;
}
} // namespace dnx
