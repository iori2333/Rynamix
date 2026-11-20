#include "dnx/platform.h"
#include "dnx/resources.h"
#include "platform_internal.h"
#include <algorithm>
#include <atomic>
#include <ctime>
#include <iterator>
#include <napi/native_api.h>
#include <physfs.h>
#include <string>
#ifdef RDNX_HARMONY_GAME_PERFORMANCE
#include <GameServiceKit/game_performance.h>
#endif

namespace dnx::platform {
namespace {
#ifdef RDNX_HARMONY_GAME_PERFORMANCE
std::atomic<bool> gamePerformanceReady{};
#endif

napi_value initializeGamePerformance(napi_env env, napi_callback_info info) {
#ifdef RDNX_HARMONY_GAME_PERFORMANCE
  std::size_t count = 2;
  napi_value args[2]{};
  char bundleName[256]{};
  char version[256]{};
  if (napi_get_cb_info(env, info, &count, args, nullptr, nullptr) != napi_ok ||
      count != 2 ||
      napi_get_value_string_utf8(env, args[0], bundleName, sizeof(bundleName),
                                 nullptr) != napi_ok ||
      napi_get_value_string_utf8(env, args[1], version, sizeof(version),
                                 nullptr) != napi_ok) {
    return nullptr;
  }
  GamePerformance_InitParameters *parameters = nullptr;
  auto result = HMS_GamePerformance_CreateInitParameters(&parameters);
  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_InitParameters_SetBundleName(parameters,
                                                              bundleName);
  }
  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_InitParameters_SetAppVersion(parameters, version);
  }
  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_Init(parameters);
  }
  if (parameters) {
    HMS_GamePerformance_DestroyInitParameters(&parameters);
  }
  gamePerformanceReady.store(result == GAME_PERFORMANCE_SUCCESS);
  SDL_Log("Game Service Kit initialization result: %d", static_cast<int>(result));
#endif
  return nullptr;
}

napi_value initMainModule(napi_env env, napi_value exports) {
  const napi_property_descriptor properties[]{
      {"initializeGamePerformance", nullptr, initializeGamePerformance, nullptr,
       nullptr, nullptr, napi_default, nullptr},
  };
  napi_define_properties(env, exports, std::size(properties), properties);
  return exports;
}

__attribute__((constructor)) void registerMainModule() {
  static napi_module module{
      .nm_version = 1,
      .nm_register_func = initMainModule,
      .nm_modname = "main",
  };
  napi_module_register(&module);
}

bool SDLCALL timestampTouch(void *, SDL_Event *event) {
  switch (event->type) {
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED: {
    // SDL forwards XComponent's boot-relative nanoseconds. Gameplay uses
    // SDL's process-relative clock, so translate the age at dispatch.
    const Uint64 now = SDL_GetTicksNS();
    timespec nativeTime{};
    if (clock_gettime(CLOCK_MONOTONIC, &nativeTime) == 0 &&
        event->common.timestamp != 0) {
      const Uint64 nativeNow =
          Uint64(nativeTime.tv_sec) * SDL_NS_PER_SECOND + nativeTime.tv_nsec;
      const Uint64 age = nativeNow - std::min(nativeNow, event->common.timestamp);
      event->common.timestamp = now - std::min(now, age);
    } else {
      event->common.timestamp = now;
    }
    break;
  }
  default:
    break;
  }
  return true;
}
} // namespace

std::filesystem::path musicPackagesDirectory() {
  return settingsFile().parent_path() / "music-packages";
}
bool initializeVfs() { return PHYSFS_init(nullptr) != 0; }
void mountDefaultResources(Vfs &vfs) { vfs.mountArchive(DNX_RESOURCE_SOURCE); }

void initializeNativeProcess() {
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "Game");
  // OHAudio's fast playback path requires 48 kHz on supported devices.
  SDL_SetHint(SDL_HINT_AUDIO_FREQUENCY, "48000");
}
SDL_Window *createWindow(std::string_view title, int width, int height) {
  SDL_SetEventFilter(timestampTouch, nullptr);
  const std::string name(title);
  return SDL_CreateWindow(name.c_str(), width, height,
                          SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
}
void reportGameScene(GameScene scene) {
#ifdef RDNX_HARMONY_GAME_PERFORMANCE
  if (!gamePerformanceReady.load()) {
    return;
  }
  GamePerformance_SceneInfo *report = nullptr;
  auto result = HMS_GamePerformance_CreateSceneInfo(&report);
  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_SceneInfo_SetSceneID(
        report, static_cast<int64_t>(scene));
  }
  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_SceneInfo_SetImportanceLevel(
        report, GAME_PERFORMANCE_SIL_LEVEL1);
  }
  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_UpdateSceneInfo(report);
  }
  if (report) {
    HMS_GamePerformance_DestroySceneInfo(&report);
  }
  SDL_Log("Game Service Kit scene %d, result: %d", static_cast<int>(scene),
          static_cast<int>(result));
#endif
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
