#pragma once
#include "dnx/grade_badge.h"
#include "dnx/model.h"

namespace dnx {
struct AppState;
enum class ResultAction { None, Retry, Library };
class ResultsStage {
public:
  void enter(AppState &state, const Score &score, bool failed);
  void update(double dt);
  ResultAction draw(AppState &state) const;
  const Score &score() const { return score_; }
  bool failed() const { return failed_; }

private:
  Score score_;
  bool failed_ = false;
  GradeBadge grade_;
  double elapsed_ = 0;
};
} // namespace dnx
