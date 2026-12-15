#pragma once

#include <array>
#include <optional>
#include <string>

#include <dnx/ending_assets.h>
#include <dnx/game/playfield_renderer.h>
#include <dnx/game/session.h>
#include <dnx/gameplay_hud.h>
#include <dnx/playfield_assets.h>
#include <dnx/replay.h>
#include <dnx/task.h>
#include <dnx/theme.h>
#ifdef RDNX_DIAGNOSTICS
#include <dnx/diagnostics/gameplay_timing.h>
#endif

namespace dnx {
struct AppState;

class GameplayStage {
public:
#ifdef RDNX_DIAGNOSTICS
  diagnostics::GameplayTiming timing;
#endif
  void prepareVisuals(const Theme &theme);

  bool visualsReady() const {
    return !visualsTask_.valid() || visualsTask_.ready();
  }

  void enter(AppState &state, UiAssets &assets);
  bool consume(AppState &state, const PointerFrame::Event &event);
  void cancelInput() { hud_.cancel(); }
  void setMinimumTouch(float minimum) { hud_.setMinimumTouch(minimum); }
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
  EndingAssets ending_;
  std::optional<std::string> loadedTheme_;
  std::string pendingTheme_;
  Task<ThemeBatch> visualsTask_;
  std::optional<Replay> recording_;
};
} // namespace dnx
