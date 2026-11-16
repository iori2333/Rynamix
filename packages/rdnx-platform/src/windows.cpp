#include "dnx/platform.h"
#include "dnx/resources.h"
#include "platform_internal.h"
#include <physfs.h>
#include <windows.h>

namespace dnx::platform {
std::filesystem::path musicPackagesDirectory() {
  return desktopMusicPackagesDirectory();
}
bool initializeVfs() { return PHYSFS_init(nullptr) != 0; }
void mountDefaultResources(Vfs &vfs) { vfs.mount(desktopResourceSource()); }

void initialize() { SetConsoleOutputCP(CP_UTF8); }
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
