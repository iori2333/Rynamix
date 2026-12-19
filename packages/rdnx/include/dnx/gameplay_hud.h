#pragma once

#include <dnx/game/input.h>
#include <dnx/ui/screens/gameplay.h>

namespace dnx {
struct AppState;
struct Theme;
class UiAssets;
class Renderer;

ui::ModeSummary gameModeSummary(const AppState &state);
render::Color difficultyTint(std::string_view difficulty);
ui::HudView hudView(const AppState &state);

class HudPresenter {
public:
  HudPresenter();
  void load(Renderer &renderer, const Theme &theme, UiAssets &assets);
  void enter(const AppState &state);
  void reset();
  void cancel();
  void setMinimumTouch(float minimum);
  bool consume(AppState &state, const PointerFrame::Event &event);
  ui::HudView view(const AppState &state);
  void draw(Renderer &renderer, const ui::HudView &view, float seconds);
  ui::HudAction takeAction() { return hud_.takeAction(); }

private:
  void prepare(Renderer &, const ui::HudView &, float seconds);
  ui::GameplayHud hud_;
  ui::Context context_;
  std::optional<PointerFrame::Id> owner_;
  int debugFps_ = -1, debugP99_ = -1;
  std::string debugText_;
};
} // namespace dnx
