#pragma once
#include "dnx/game/model.h"
#include "dnx/grade_badge.h"
#include "dnx/ui/screens/results.h"
#include <optional>
#include <span>
#include <vector>

namespace dnx {
struct AppState;
struct RankEntry;
struct SongEntry;
class Interface;
class ResultsStage {
public:
  void enter(AppState &state, const Score &score, bool failed);
  void enterRank(AppState &state, const RankEntry &rank,
                 std::span<const Score> stages, bool failed);
  void mount(ui::Context &context, Interface &interface);
  void update(double dt) { elapsed_ += dt; }
  void drawGrade(AppState &state, float opacity) const;
  std::vector<ui::ResultEvent> takeEvents() { return page_.takeEvents(); }
  void selectStage(AppState &state, std::size_t index);
  ResourceId rankCover(const AppState &state) const;
  const Score &score() const { return score_; }
  bool failed() const { return failed_; }

private:
  void prepare(AppState &state, Grade grade);
  void updateDetail(AppState &state);
  ui::ResultsPage page_;
  bool hasGrade_ = false;
  const SongEntry *rankStageSong(const AppState &state,
                                 std::size_t index) const;
  Score score_;
  std::int64_t points_ = 0;
  const RankEntry *rank_ = nullptr;
  std::vector<Score> stageScores_;
  std::optional<std::size_t> selectedStage_;
  Grade overallGrade_ = Grade::F;
  bool failed_ = false;
  GradeBadge grade_;
  double elapsed_ = 0;
};
} // namespace dnx
