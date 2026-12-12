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
  void enter(AppState &state, UiAssets &assets);
  bool consume(AppState &state, const PointerFrame::Event &event);
  void cancelInput() { hud_.cancel(); }
  bool update(AppState &state, const PointerFrame &input, bool interactive,
              double dt);
  ui::HudAction draw(AppState &state, float seconds);
  void restart(AppState &state);
  void seek(AppState &state, double bars);
  std::optional<Replay> takeReplay(game::RunResult &result);

private:
  void loadVisuals(AppState &state, const Theme &theme);
  void resetPresentation(AppState &state);
  game::PlayfieldRenderer playfield_;
  PlayfieldAssets assets_;
  HudPresenter hud_;
  GameplayEnding ending_;
  std::optional<std::string> loadedTheme_;
  std::optional<Replay> recording_;
};
} // namespace dnx
