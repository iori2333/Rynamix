#include <algorithm>

#include <dnx/theme.h>
#include <dnx/ui_assets.h>

namespace dnx {
namespace {
void loadIcons(ui::IconCache &cache, const Theme &theme) {
  static constexpr std::array keys{
      "icons.settings",   "icons.close",     "icons.back",
      "icons.forward",    "icons.retry",     "icons.replay",
      "icons.play",       "icons.pause",     "icons.sort",
      "icons.narrow",     "icons.mirror",    "icons.character",
      "icons.bleed",      "icons.accel",     "icons.auto",
      "icons.background", "icons.chevronUp", "icons.chevronDown",
      "icons.rank",       "icons.songs"};
  static_assert(keys.size() == static_cast<std::size_t>(ui::IconId::None));

  for (std::size_t i = 0; i < keys.size(); ++i) {
    const auto key = keys[i];
    auto svg = theme.load(key, [&](const ResourceId &file) {
      auto data = resources().read(file);
      // Validate external overrides while the default slot is still available.
      if (file != theme.defaults->at(key)) {
        render::Image::svg(data, {1, 1});
      }
      return data;
    });
    cache.set(static_cast<ui::IconId>(i), std::move(svg));
  }
}
} // namespace

void UiAssets::load(Renderer &renderer, const Theme &theme) {
  window_ = renderer.window();
  refreshTouch();
  auto icons = std::make_shared<ui::IconCache>(renderer.device());
  loadIcons(*icons, theme);
  icons_ = std::move(icons);
  progress_ = {};
  const std::array paths{theme.file("fonts.text"), theme.file("fonts.title")};
  if (paths == fontPaths_) {
    return;
  }
  ui::Fonts fonts;
  const auto readFont = [](const ResourceId &file) {
    return std::make_shared<ResourceBytes>(
        resources().read(file, 64 * 1024 * 1024));
  };
  theme.load("fonts.text",
             [&](const ResourceId &file) { fonts.setText(readFont(file)); });
  theme.load("fonts.title",
             [&](const ResourceId &file) { fonts.setTitle(readFont(file)); });
  fonts_ = std::move(fonts);
  fontPaths_ = paths;
}

const ui::ProgressStrip &UiAssets::progress(Renderer &renderer,
                                            const Theme &theme) {
  if (!progress_.body.valid()) {
    progress_ =
        ThemeLoader(renderer, theme)
            .buildGroup<4>("layout.progress",
                           {"core.body", "core.head", "glow.body", "glow.head"},
                           [&](const auto &images) {
                             return ui::ProgressStrip::compose(
                                 renderer.device(), images);
                           });
  }
  return progress_;
}

ui::Style UiAssets::bind(ui::Style style) {
  style.icons = icons_;
  style.minTouch = minimumTouch_;
  return style;
}

void UiAssets::refreshTouch() { minimumTouch_ = minimumTouch(window_); }

void UiAssets::clear() {
  progress_ = {};
  icons_.reset();
  fonts_ = {};
  fontPaths_ = {};
  window_ = nullptr;
  minimumTouch_ = 0;
}

float UiAssets::minimumTouch([[maybe_unused]] SDL_Window *window) {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_OPENHARMONY)
  int width = 0, height = 0;
  SDL_GetWindowSizeInPixels(window, &width, &height);
  const auto scale =
      std::min(width / float(canvas::width), height / float(canvas::height));
  if (scale > 0) {
    return 48 * SDL_GetWindowDisplayScale(window) / scale;
  }
#endif
  return 0;
}
} // namespace dnx
