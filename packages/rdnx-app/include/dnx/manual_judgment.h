#pragma once

#include "dnx/game/judgment.h"
#include "dnx/input.h"

namespace dnx {
struct AppState;
class FieldRenderer;

class ManualJudgment {
public:
  void reset();
  void process(AppState &state, JudgmentRun &judgments, FieldRenderer &field,
               const PointerInput &input, double dt, Uint64 frameTime);

private:
  struct Frame;
  struct HoldState {
    NoteSide side;
    std::size_t headIndex;
    std::size_t tailIndex;
    int unheldFrames;
  };

  std::vector<HoldState> holds_;
  std::array<std::optional<PointerInput::Id>, 2> mixerPointers_;
};
} // namespace dnx
