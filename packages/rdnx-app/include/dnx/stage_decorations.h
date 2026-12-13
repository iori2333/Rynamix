#pragma once

#include "dnx/decoration_assets.h"
#include "dnx/image_assets.h"
#include "dnx/ui/screens/decorations.h"

namespace dnx {
class App;
class UiAssets;
struct AppState;

class DecorationStage {
public:
  void enter(AppState &state, ui::Context &context, UiAssets &assets);
  void apply(App &app, AppState &state);
  void leave();
  void update(double dt);
  bool processInput(const PointerFrame::Event &event);
  void stopMotion() { preview_.stop(page_.motion()); }
  void prepare(AppState &state, ui::Context &context, float characterRate);

private:
  void updateEffects(const AppState &state);
  ui::DecorationsPage page_;
  DecorationAssets preview_;
  ThumbnailCache thumbnails_;
  double frameTime_ = 0;
};
} // namespace dnx
