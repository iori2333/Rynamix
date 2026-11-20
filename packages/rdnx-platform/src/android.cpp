#include "dnx/platform.h"
#include "dnx/resources.h"
#include "platform_internal.h"
#include <jni.h>
#include <physfs.h>
#include <string>

namespace dnx::platform {
std::filesystem::path musicPackagesDirectory() {
  return settingsFile().parent_path() / "music-packages";
}
bool initializeVfs() {
  auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  const PHYSFS_AndroidInit init{env, activity};
  const bool result = PHYSFS_init(reinterpret_cast<const char *>(&init)) != 0;
  env->DeleteLocalRef(activity);
  return result;
}
void mountDefaultResources(Vfs &vfs) { vfs.mountArchive(DNX_RESOURCE_SOURCE); }

void initializeNativeProcess() {}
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
