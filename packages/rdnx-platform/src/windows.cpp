#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "platform_internal.h"
#include <windows.h>

namespace dnx::platform {
void initialize() { SetConsoleOutputCP(CP_UTF8); }
std::filesystem::path assetsDirectory() { return pathFromUtf8(DNX_ASSET_DIR); }
SDL_Window *createWindow(std::string_view title, int width, int height) {
  return createDesktopWindow(title, width, height);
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
