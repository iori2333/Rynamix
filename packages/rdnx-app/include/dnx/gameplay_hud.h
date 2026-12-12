#pragma once
#include "dnx/game/model.h"
#include "dnx/gameplay_theme.h"
#include "dnx/hud_strips.h"
#include "dnx/render.h"
#include <string_view>
struct ImDrawList;
namespace dnx {
struct AppState;
struct Layout;
enum class GameplayAction { None, TogglePlayback, Library, Restart };
class GameplayHud {
public:
  void load(Renderer &renderer, const GameplayTheme &theme);
  void reset() { pauseProgress_ = 0; }
  void update(bool paused, double dt);
  GameplayAction draw(const AppState &state, const Score &score,
                      const Health &health, int combo,
                      bool interactive = true) const;

private:
  enum class Alignment { Left, Right };
  void number(ImDrawList &draw, const Layout &layout, std::string_view value,
              float edgeX, Alignment alignment, Color color) const;
  HudColors colors_;
  ProgressStrip progress_;
  float pauseProgress_ = 0;
};
} // namespace dnx
