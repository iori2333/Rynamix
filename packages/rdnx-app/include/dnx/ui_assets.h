#pragma once
#include "dnx/icons.h"
#include "dnx/render.h"
#include <array>
#include <optional>

namespace dnx {
// Owns the active theme's shared font data and lazily rasterized icons.
class UiAssets {
public:
  bool load(Renderer &renderer, const Theme &theme);
  void clear();
  ui::IconCache &icons() { return *icons_; }
  const auto &text() const { return fonts_[0].data; }
  const auto &title() const { return fonts_[1].data; }
  static float minimumTouch(SDL_Window *window);

private:
  struct LoadedFont {
    std::shared_ptr<ResourceBytes> data;
    render::Font face;
  };
  std::array<LoadedFont, 2> fonts_;
  std::optional<ui::IconCache> icons_;
  std::array<ResourceId, 2> fontPaths_;
};
} // namespace dnx
