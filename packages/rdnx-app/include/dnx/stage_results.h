#pragma once
#include "dnx/particles.h"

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
  Texture grade_, light_;
  ParticleProfile glow_;
  double elapsed_ = 0;
};
} // namespace dnx
