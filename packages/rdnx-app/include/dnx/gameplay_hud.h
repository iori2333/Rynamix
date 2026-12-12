#pragma once
#include "dnx/game/input.h"
#include "dnx/hud_strips.h"
#include "dnx/ui/screens/gameplay.h"

namespace dnx {
struct AppState;
struct Theme;
class UiAssets;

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
  bool consume(AppState &state, const PointerFrame::Event &event);
  void draw(Renderer &renderer, const ui::HudView &view, float seconds);
  ui::HudAction takeAction() { return hud_.takeAction(); }

private:
  void prepare(Renderer &, const ui::HudView &, float seconds);
  ui::GameplayHud hud_;
  ui::Context context_;
  std::optional<PointerFrame::Id> owner_;
  ProgressStrip progress_;
  render::Font title_, caption_, digits_;
  std::string theme_;
  render::TextureView pause_;
};
} // namespace dnx
