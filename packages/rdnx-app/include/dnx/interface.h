#pragma once
#include "dnx/render.h"
#include "dnx/touch_ui.h"
#include "dnx/ui/style.h"
#include "dnx/ui_assets.h"
#include <array>
#include <cstdint>
#include <imgui.h>
#include <optional>
#include <vector>

struct ImGuiContext;

namespace dnx {
class App;
struct Theme;
class Interface {
public:
  void init(Renderer &renderer);
  void useTheme(Renderer &renderer, const Theme &theme);
  void shutdown();
  void ensureLegacy();
  UiAssets &assets() { return assets_; }
  void processEvent(const SDL_Event &event);
  void beginFrame();
  ui::Style menuStyle();
  render::TextureView menuIcon(ui::Icon icon, int pixels);
  void drawNavigation(App &app);
  bool navigationContains(float x, float y) const;
  void endFrame(Renderer &renderer);
  ui::TouchUi &touch() { return touch_; }

private:
  void installLegacyFonts();
  Renderer *renderer_ = nullptr;
  UiAssets assets_;
  std::array<render::Font, ui::Style::sizes.size()> menuFonts_;
  ImGuiContext *context_ = nullptr;
  SDL_Window *window_ = nullptr;
  float scale_ = 1;
  ImGuiStyle baseStyle_;
  SDL_FRect navigationBounds_{};
  ui::TouchUi touch_;
};
} // namespace dnx
