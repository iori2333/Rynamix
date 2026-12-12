#pragma once
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/hit_effects.h"
#include "dnx/manual_judgment.h"
#include "dnx/note_renderer.h"
#include "dnx/replay.h"
#include <array>
#include <optional>
#include <string>

namespace dnx {
struct AppState;
class GameplayStage {
public:
  static constexpr double leadInDuration = 1.0;
  void enter(AppState &state);
  bool update(AppState &state, const PointerInput &input, bool interactive,
              double dt);
  GameplayAction draw(AppState &state, double leadInRemaining);
  void restart(AppState &state);
  void seek(AppState &state, double bars);
  void releaseEndingVideo() { ending_.releaseVideo(); }
  std::optional<Replay> takeReplay();
  bool finishing() const { return ending_.active(); }
  const JudgmentRun &judgments() const { return judgments_; }

private:
  void loadHud(AppState &state, const GameplayTheme &theme);
  void beginEnding(AppState &state, EndingKind kind);
  void judgeFrame(AppState &state, const PointerInput &input, bool interactive,
                  double dt, Uint64 frameTime);
  NoteRenderer notes_;
  FieldRenderer field_;
  HitEffects effects_;
  GameplayHud hud_;
  GameplayEnding ending_;
  JudgmentRun judgments_;
  ChordHighlights chordHighlights_;
  ManualJudgment manualJudgment_;
  std::optional<std::string> loadedTheme_;
  double lastNoteBars_ = 0;
  bool audioFadeStarted_ = false;
  std::optional<Replay> recording_;
  std::size_t replayFrame_ = 0;
  PointerInput replayInput_;
};
} // namespace dnx
