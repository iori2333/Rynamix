#include <SDL3/SDL.h>
#include <physfs.h>

#include <dnx/pathutil.h>
#include <dnx/resources.h>
#include "app_icon_data.inc"
#include "platform_internal.h"

namespace dnx::platform {
namespace {
std::filesystem::path desktopPath(std::string_view value) {
  const auto path = pathFromUtf8(value);
  return path.is_absolute() ? path : pathFromUtf8(SDL_GetBasePath()) / path;
}
} // namespace

std::filesystem::path musicPackagesDirectory() {
  return desktopPath(DNX_MUSIC_PACKAGES_DIR);
}

std::filesystem::path themesDirectory() { return desktopPath(DNX_THEMES_DIR); }
bool initializeVfs() { return PHYSFS_init(nullptr) != 0; }

void mountDefaultResources(Vfs &vfs) {
  vfs.mount(desktopPath(DNX_RESOURCE_SOURCE));
}

SDL_Window *createWindow(std::string_view title, int width, int height) {
  const std::string name(title);
  auto *window =
      SDL_CreateWindow(name.c_str(), width, height,
                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (window) {
    if (auto *icon = SDL_CreateSurface(app_icon::kSize, app_icon::kSize,
                                       SDL_PIXELFORMAT_RGBA32)) {
      SDL_memcpy(icon->pixels, app_icon::kRgba, sizeof(app_icon::kRgba));
      SDL_SetWindowIcon(window, icon);
      SDL_DestroySurface(icon);
    }
    SDL_SetWindowMinimumSize(window, 640, 360);
    SDL_SetWindowAspectRatio(window, 16.f / 9, 16.f / 9);
  }
  return window;
}

LifecycleEvent classifyLifecycleEvent(const SDL_Event &event) {
  switch (event.type) {
  case SDL_EVENT_WINDOW_MINIMIZED:
    return LifecycleEvent::Suspend;
  case SDL_EVENT_WINDOW_RESTORED:
    return LifecycleEvent::Resume;
  default:
    return LifecycleEvent::None;
  }
}
} // namespace dnx::platform
