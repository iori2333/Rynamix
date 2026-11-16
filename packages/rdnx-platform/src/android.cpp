#include "dnx/platform.h"
#include "platform_internal.h"
#include <string>

namespace dnx::platform {
void initialize() {}
std::filesystem::path assetsDirectory() { return {}; }
SDL_Window *createWindow(std::string_view title, int width, int height) {
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  const std::string name(title);
  return SDL_CreateWindow(name.c_str(), width, height,
                          SDL_WINDOW_FULLSCREEN |
                              SDL_WINDOW_HIGH_PIXEL_DENSITY);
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
