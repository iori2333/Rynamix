#pragma once
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/hit_effects.h"
#include "dnx/input.h"
#include "dnx/note_renderer.h"
#include "dnx/replay.h"
#include <array>
#include <optional>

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
  struct HoldState {
    NoteSide side;
    std::size_t headIndex;
    std::size_t tailIndex;
    int unheldFrames;
  };

  void loadHud(AppState &state);
  void processInput(AppState &state, const PointerInput &input, double dt,
                    Uint64 frameTime);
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
  std::vector<HoldState> holds_;
  std::array<std::optional<PointerInput::Id>, 2> mixerPointers_;
  bool hudLoaded_ = false;
  double lastNoteBars_ = 0;
  bool audioFadeStarted_ = false;
  std::optional<Replay> recording_;
  std::size_t replayFrame_ = 0;
  PointerInput replayInput_;
};
} // namespace dnx
