#pragma once

#include <optional>
#include <span>
#include <vector>

#include <dnx/game/model.h>
#include <dnx/grade_assets.h>
#include <dnx/resources.h>
#include <dnx/ui/screens/results.h>

namespace dnx {
struct AppState;
struct RankEntry;
struct SongEntry;
class UiAssets;

class ResultsStage {
public:
  void enter(AppState &state, const Score &score, bool failed);
  void enterRank(AppState &state, const RankEntry &rank,
                 std::span<const Score> stages, bool failed);
  void mount(ui::Context &context, UiAssets &assets);
  void update(double dt) { page_.advance(dt); }
  std::vector<ui::ResultEvent> takeEvents() { return page_.takeEvents(); }
  void selectStage(AppState &state, std::size_t index);
  ResourceId rankCover(const AppState &state) const;
  const Score &score() const { return score_; }
  bool failed() const { return failed_; }

private:
  void prepare(AppState &state, Grade grade);
  void updateDetail(AppState &state);
  ui::ResultsPage page_;
  const SongEntry *rankStageSong(const AppState &state,
                                 std::size_t index) const;
  Score score_;
  std::int64_t points_ = 0;
  const RankEntry *rank_ = nullptr;
  std::vector<Score> stageScores_;
  std::optional<std::size_t> selectedStage_;
  Grade overallGrade_ = Grade::F;
  bool failed_ = false;
  GradeAssets grade_;
};
} // namespace dnx
