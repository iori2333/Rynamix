#include <dnx/resources.h>
#include "mobile/mobile.h"
#include "platform_internal.h"

namespace dnx::platform {
namespace {
bool SDLCALL timestampTouch(void *, SDL_Event *event) {
  switch (event->type) {
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED:
    event->common.timestamp = touchTimestamp(event->common.timestamp);
    break;
#ifdef SDL_PLATFORM_OPENHARMONY
  case SDL_EVENT_WINDOW_RESIZED:
  case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    onHarmonyWindowResized(event->window.windowID, event->window.data1,
                           event->window.data2);
    break;
#endif
  }
  return true;
}
} // namespace

std::filesystem::path musicPackagesDirectory() {
  return settingsFile().parent_path() / "music-packages";
}

std::filesystem::path themesDirectory() {
  return settingsFile().parent_path() / "themes";
}

void mountDefaultResources(Vfs &vfs) { vfs.mountArchive(DNX_RESOURCE_SOURCE); }

SDL_Window *createWindow(std::string_view title, int width, int height) {
  SDL_SetEventFilter(timestampTouch, nullptr);
  const std::string name(title);
  SDL_Window *window =
      SDL_CreateWindow(name.c_str(), width, height,
                       SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
#ifdef SDL_PLATFORM_OPENHARMONY
  onHarmonyWindowCreated(window);
#endif
  return window;
}

LifecycleEvent classifyLifecycleEvent(const SDL_Event &event) {
  switch (event.type) {
  case SDL_EVENT_WILL_ENTER_BACKGROUND:
    return LifecycleEvent::Suspend;
  case SDL_EVENT_DID_ENTER_FOREGROUND:
    return LifecycleEvent::Resume;
  default:
    return LifecycleEvent::None;
  }
}
} // namespace dnx::platform
