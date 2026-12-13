#include <physfs.h>

#include <dnx/pathutil.h>
#include <dnx/resources.h>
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
