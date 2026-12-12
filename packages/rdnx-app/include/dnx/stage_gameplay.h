#pragma once
#include "dnx/field_renderer.h"
#include "dnx/game/session.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/hit_effects.h"
#include "dnx/note_renderer.h"
#include "dnx/replay.h"
#include <array>
#include <optional>
#include <string>

namespace dnx {
struct AppState;
class GameplayStage {
public:
  void enter(AppState &state);
  bool update(AppState &state, const PointerFrame &input, bool interactive,
              double dt);
  GameplayAction draw(AppState &state);
  void restart(AppState &state);
  void seek(AppState &state, double bars);
  std::optional<Replay> takeReplay(game::RunResult &result);

private:
  void loadHud(AppState &state, const GameplayTheme &theme);
  void resetPresentation(AppState &state);
  NoteRenderer notes_;
  FieldRenderer field_;
  HitEffects effects_;
  GameplayHud hud_;
  GameplayEnding ending_;
  ChordHighlights chordHighlights_;
  std::optional<std::string> loadedTheme_;
  std::optional<Replay> recording_;
};
} // namespace dnx
