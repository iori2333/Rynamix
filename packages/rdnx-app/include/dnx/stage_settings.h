#pragma once
#include "dnx/input.h"
#include "dnx/text.h"
#include "dnx/ui/screens/settings.h"
#include <optional>

namespace dnx {
class App;
class Interface;
class SettingsStage {
public:
  void enter(App &, Interface &);
  void leave(App &);
  void cancel(App &);
  void processEvent(App &, const SDL_Event &, const PointerFrame::Event *);
  void advance(float dt) { context_.advance(dt); }
  void apply(App &);
  bool prepare(App &, Interface &);
  void draw(render::Canvas &canvas) { context_.draw(canvas); }

private:
  ui::SettingsPage page_;
  ui::Context context_;
  std::optional<PointerFrame::Id> pointer_;
  std::optional<Language> language_;
  std::string theme_, fps_;
  float scale_ = 0;
  int fpsValue_ = -1;
};
} // namespace dnx
