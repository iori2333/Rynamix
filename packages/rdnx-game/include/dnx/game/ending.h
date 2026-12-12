#pragma once

namespace dnx {
enum class EndingKind { None, AllPerfect, FullCombo, Cleared, Failed };

namespace game {
struct EndingDurations {
  double allPerfect = 0;
  double fullCombo = 0;
  double failed = 0;
};
struct EndingState {
  EndingKind kind = EndingKind::None;
  double elapsed = 0;
  bool active() const { return kind != EndingKind::None; }
  bool failed() const { return kind == EndingKind::Failed; }
  bool advance(double dt, bool musicFinished, EndingDurations durations);
};
} // namespace game
} // namespace dnx
