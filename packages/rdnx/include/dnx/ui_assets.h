#pragma once

#include <memory>

#include <dnx/render.h>
#include <dnx/resources.h>
#include <dnx/ui/fonts.h>
#include <dnx/ui/icon.h>
#include <dnx/ui/screens/gameplay.h>

namespace dnx {
struct Theme;

class UiAssets {
public:
  void load(Renderer &renderer, const Theme &theme);
  void clear();
  void invalidateIcons() { icons_->invalidate(); }
  ui::Style menuStyle() { return bind(fonts_.menu()); }
  ui::Style selectionStyle() { return bind(fonts_.selection()); }
  ui::Style resultsStyle() { return bind(fonts_.results()); }
  ui::Style gameplayStyle() { return bind(fonts_.gameplay()); }
  render::FontView digits() const { return fonts_.digits(); }
  const ui::ProgressStrip &progress(Renderer &, const Theme &);
  void refreshTouch();
  float touchSize() const { return minimumTouch_; }
  static float minimumTouch(SDL_Window *window);

private:
  ui::Style bind(ui::Style style);
  ui::ProgressStrip progress_;
  ui::Fonts fonts_;
  std::shared_ptr<ui::IconCache> icons_;
  std::array<ResourceId, 2> fontPaths_;
  SDL_Window *window_ = nullptr;
  float minimumTouch_ = 0;
};
} // namespace dnx
