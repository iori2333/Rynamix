#pragma once
#include "dnx/game/mixer.h"

namespace dnx::game {
struct JudgmentInput {
  const Chart &chart;
  const JudgeWindows &windows;
  double nowBars;
  double rate;
  float pianoWidth;
};

class ManualJudgment {
public:
  void reset();
  void process(const JudgmentInput &state, JudgmentRun &judgments,
               MixerState &mixer, const PointerFrame &input, double dt,
               std::uint64_t frameTime, std::vector<NoteType> &sounds);

private:
  struct Frame;
  struct HoldState {
    NoteSide side;
    std::size_t headIndex;
    std::size_t tailIndex;
    int unheldFrames;
  };

  std::vector<HoldState> holds_;
};
} // namespace dnx::game
