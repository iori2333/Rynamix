#pragma once
#include "dnx/game/playfield_renderer.h"
#include "dnx/game/session.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/playfield_assets.h"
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
  void loadVisuals(AppState &state, const GameplayTheme &theme);
  void resetPresentation(AppState &state);
  game::PlayfieldRenderer playfield_;
  game::FieldAnimations animations_;
  PlayfieldAssets assets_;
  GameplayHud hud_;
  GameplayEnding ending_;
  std::optional<std::string> loadedTheme_;
  std::optional<Replay> recording_;
};
} // namespace dnx
