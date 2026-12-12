#include "dnx/ui_assets.h"
#include "dnx/theme.h"
#include "dnx/ui/style.h"
#include <algorithm>

namespace dnx {
bool UiAssets::load(Renderer &renderer, const Theme &theme) {
  icons_.emplace(renderer.device(), theme);
  const std::array paths{theme.file("fonts.text"), theme.file("fonts.title")};
  if (paths == fontPaths_)
    return false;
  const auto load = [](const ResourceId &file, render::FontView fallback = {}) {
    auto data = std::make_shared<ResourceBytes>(
        resources().read(file, 64 * 1024 * 1024));
    if (data->empty())
      throw std::invalid_argument("Empty font");
    return LoadedFont{
        data, render::Font::load(data, ui::Style::size(ui::TextSize::Body),
                                 fallback)};
  };
  auto text = theme.load("fonts.text",
                         [&](const ResourceId &file) { return load(file); });
  auto title = theme.load("fonts.title", [&](const ResourceId &file) {
    return load(file, text.face.view());
  });
  fonts_ = {std::move(text), std::move(title)};
  fontPaths_ = paths;
  return true;
}
void UiAssets::clear() {
  icons_.reset();
  fonts_ = {};
  fontPaths_ = {};
}
float UiAssets::minimumTouch([[maybe_unused]] SDL_Window *window) {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_OPENHARMONY)
  int width = 0, height = 0;
  SDL_GetWindowSizeInPixels(window, &width, &height);
  const auto scale =
      std::min(width / float(canvas::width), height / float(canvas::height));
  if (scale > 0)
    return 48 * SDL_GetWindowDisplayScale(window) / scale;
#endif
  return 0;
}
} // namespace dnx
