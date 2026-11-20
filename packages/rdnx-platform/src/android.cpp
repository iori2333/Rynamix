#include "dnx/platform.h"
#include "dnx/resources.h"
#include "platform_internal.h"
#include <algorithm>
#include <jni.h>
#include <physfs.h>
#include <string>

namespace {
thread_local Uint64 touchTime = 0;

bool SDLCALL timestampTouch(void *, SDL_Event *event) {
  if (touchTime && (event->type == SDL_EVENT_FINGER_DOWN ||
                    event->type == SDL_EVENT_FINGER_MOTION ||
                    event->type == SDL_EVENT_FINGER_UP ||
                    event->type == SDL_EVENT_FINGER_CANCELED)) {
    event->common.timestamp = touchTime;
  }
  return true;
}

void audioHint(JNIEnv *env, jstring value, const char *hint) {
  if (value) {
    const char *text = env->GetStringUTFChars(value, nullptr);
    if (text) {
      if (SDL_atoi(text) > 0) {
        SDL_SetHint(hint, text);
      }
      env->ReleaseStringUTFChars(value, text);
    }
  }
}
} // namespace

extern "C" JNIEXPORT void JNICALL
Java_dev_rynamix_RynamixActivity_setTouchEventAge(JNIEnv *, jclass, jlong age) {
  if (age < 0) {
    touchTime = 0;
    return;
  }
  const Uint64 now = SDL_GetTicksNS();
  touchTime = now - std::min(now, static_cast<Uint64>(age) * SDL_NS_PER_MS);
}

extern "C" JNIEXPORT void JNICALL
Java_dev_rynamix_RynamixActivity_configureAudio(JNIEnv *env, jclass,
                                                jstring rate, jstring burst) {
  audioHint(env, rate, SDL_HINT_AUDIO_FREQUENCY);
  audioHint(env, burst, SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES);
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "Game");
}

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
  SDL_SetEventFilter(timestampTouch, nullptr);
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
