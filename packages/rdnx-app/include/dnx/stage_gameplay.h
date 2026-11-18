#pragma once
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/hit_effects.h"
#include "dnx/note_renderer.h"
#include <array>

namespace dnx {
struct AppState;
class GameplayStage {
public:
  void enter(AppState &state);
  bool update(AppState &state, double dt);
  GameplayAction draw(AppState &state);
  void restart(AppState &state);
  void seek(AppState &state, double bars);
  void preview(AppState &state, DevelopmentResult result);
  bool finishing() const { return ending_.active(); }
  const JudgmentRun &judgments() const { return judgments_; }

private:
  void loadHud(AppState &state);
  void beginEnding(AppState &state, EndingKind kind);
  NoteRenderer notes_;
  FieldRenderer field_;
  HitEffects effects_;
  GameplayHud hud_;
  GameplayEnding ending_;
  JudgmentRun judgments_;
  bool hudLoaded_ = false;
  bool audioFadeStarted_ = false;
};
} // namespace dnx
