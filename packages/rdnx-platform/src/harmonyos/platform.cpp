#include <algorithm>
#include <atomic>
#include <ctime>
#include <iterator>

#include <napi/native_api.h>
#include <physfs.h>
#ifdef RDNX_HARMONY_GAME_PERFORMANCE
#include <GameServiceKit/game_performance.h>
#endif

#include "mobile/mobile.h"
#include "platform_internal.h"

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
    result =
        HMS_GamePerformance_InitParameters_SetAppVersion(parameters, version);
  }

  if (result == GAME_PERFORMANCE_SUCCESS) {
    result = HMS_GamePerformance_Init(parameters);
  }

  if (parameters) {
    HMS_GamePerformance_DestroyInitParameters(&parameters);
  }

  gamePerformanceReady.store(result == GAME_PERFORMANCE_SUCCESS);
  SDL_Log("Game Service Kit initialization result: %d",
          static_cast<int>(result));
#endif
  return nullptr;
}

napi_value initMainModule(napi_env env, napi_value exports) {
  const napi_property_descriptor properties[]{
      {"initializeGamePerformance", nullptr, initializeGamePerformance, nullptr,
       nullptr, nullptr, napi_default, nullptr},
  };
  napi_define_properties(env, exports, std::size(properties), properties);
  initHarmonyFilePickerNapi(env, exports);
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

} // namespace

std::uint64_t touchTimestamp(std::uint64_t timestamp) {
  // XComponent timestamps are boot-relative. Preserve the age at dispatch.
  const auto now = ticks().count();
  timespec nativeTime{};
  if (!timestamp || clock_gettime(CLOCK_MONOTONIC, &nativeTime) != 0) {
    return now;
  }
  const std::uint64_t nativeNow =
      std::uint64_t(nativeTime.tv_sec) * SDL_NS_PER_SECOND + nativeTime.tv_nsec;
  const auto age = nativeNow - std::min(nativeNow, timestamp);
  return now - std::min(now, age);
}

bool initializeVfs() { return PHYSFS_init(nullptr) != 0; }

void initializeNativeProcess() {
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "Game");
  // OHAudio's fast playback path requires 48 kHz on supported devices.
  SDL_SetHint(SDL_HINT_AUDIO_FREQUENCY, "48000");
  // The ArkTS window layer keeps the screen on; SDL's OpenHarmony screensaver
  // hook toggles that state in reverse during video initialization.
  SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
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
} // namespace dnx::platform
