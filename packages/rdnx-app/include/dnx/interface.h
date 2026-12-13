#pragma once
#include "dnx/render.h"
#include "dnx/ui/style.h"
#include "dnx/ui_assets.h"
#include <array>
#include <initializer_list>

namespace dnx {
struct Theme;
class Interface {
public:
  void useTheme(Renderer &renderer, const Theme &theme);
  void shutdown();
  UiAssets &assets() { return assets_; }
  ui::Style menuStyle();
  ui::Style selectionStyle();
  ui::Style resultsStyle();
  render::TextureView menuIcon(ui::Icon icon, int pixels);

private:
  void addTitleFaces(ui::Style &style,
                     std::initializer_list<ui::TextSize> roles);
  UiAssets assets_;
  std::array<render::Font, ui::Style::sizes.size()> menuFonts_, titleFonts_;
  SDL_Window *window_ = nullptr;
};
} // namespace dnx
