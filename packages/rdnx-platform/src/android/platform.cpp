#include <algorithm>

#include <jni.h>
#include <physfs.h>

#include "mobile/mobile.h"
#include "platform_internal.h"

namespace {
thread_local Uint64 touchTime = 0;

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
bool initializeVfs() {
  auto *env = static_cast<JNIEnv *>(SDL_GetAndroidJNIEnv());
  auto activity = static_cast<jobject>(SDL_GetAndroidActivity());
  const PHYSFS_AndroidInit init{env, activity};
  const bool result = PHYSFS_init(reinterpret_cast<const char *>(&init)) != 0;
  env->DeleteLocalRef(activity);
  return result;
}

void initializeNativeProcess() {
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
}

std::uint64_t touchTimestamp(std::uint64_t timestamp) {
  return touchTime ? touchTime : timestamp;
}
} // namespace dnx::platform
