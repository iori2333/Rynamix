#include <algorithm>
#include <atomic>
#include <ctime>
#include <iterator>
#include <mutex>

#include <multimodalinput/oh_input_manager.h>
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

std::mutex touchInterceptorMutex;
bool touchInterceptorActive = false;
std::atomic<SDL_WindowID> activeWindowId{0};
std::atomic<int> activeWindowWidth{0};
std::atomic<int> activeWindowHeight{0};

std::uint64_t monotonicNowNs() {
  timespec nativeTime{};
  if (clock_gettime(CLOCK_MONOTONIC, &nativeTime) != 0) {
    return 0;
  }
  return std::uint64_t(nativeTime.tv_sec) * SDL_NS_PER_SECOND +
         nativeTime.tv_nsec;
}

void onInterceptedMouseEvent(const Input_MouseEvent *) {}
void onInterceptedAxisEvent(const Input_AxisEvent *) {}

void onInterceptedTouchEvent(const Input_TouchEvent *touchEvent) {
  if (!touchEvent) {
    return;
  }

  SDL_EventType sdlType = SDL_EVENT_FIRST;
  switch (OH_Input_GetTouchEventAction(touchEvent)) {
  case TOUCH_ACTION_DOWN:
    sdlType = SDL_EVENT_FINGER_DOWN;
    break;
  case TOUCH_ACTION_MOVE:
    sdlType = SDL_EVENT_FINGER_MOTION;
    break;
  case TOUCH_ACTION_UP:
    sdlType = SDL_EVENT_FINGER_UP;
    break;
  case TOUCH_ACTION_CANCEL:
    sdlType = SDL_EVENT_FINGER_CANCELED;
    break;
  default:
    return;
  }

  const SDL_WindowID windowId = activeWindowId.load(std::memory_order_relaxed);
  const int width = activeWindowWidth.load(std::memory_order_relaxed);
  const int height = activeWindowHeight.load(std::memory_order_relaxed);
  if (windowId == 0 || width <= 0 || height <= 0) {
    return;
  }

  const int32_t fingerId = OH_Input_GetTouchEventFingerId(touchEvent);
  const int32_t windowX = OH_Input_GetTouchEventWindowX(touchEvent);
  const int32_t windowY = OH_Input_GetTouchEventWindowY(touchEvent);
  const int32_t displayX = OH_Input_GetTouchEventDisplayX(touchEvent);
  const int32_t displayY = OH_Input_GetTouchEventDisplayY(touchEvent);
  const int64_t actionTimeUs = OH_Input_GetTouchEventActionTime(touchEvent);
  const double pressure = OH_Input_GetTouchEventPressure(touchEvent);

  const bool useDisplay =
      windowX == 0 && windowY == 0 && (displayX != 0 || displayY != 0);
  const int x = useDisplay ? displayX : windowX;
  const int y = useDisplay ? displayY : windowY;

  SDL_Event event{};
  event.type = sdlType;
  event.tfinger.timestamp = actionTimeUs > 0
                                ? static_cast<Uint64>(actionTimeUs) * 1000ULL
                                : monotonicNowNs();
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = static_cast<SDL_FingerID>(fingerId) + 1;
  event.tfinger.x = static_cast<float>(x) / static_cast<float>(width);
  event.tfinger.y = static_cast<float>(y) / static_cast<float>(height);
  event.tfinger.pressure = static_cast<float>(pressure);
  event.tfinger.windowID = windowId;
  SDL_PushEvent(&event);
}

Input_InterceptorEventCallback touchInterceptorCallback{
    .mouseCallback = onInterceptedMouseEvent,
    .touchCallback = onInterceptedTouchEvent,
    .axisCallback = onInterceptedAxisEvent,
};

void setTouchInterceptorEnabled(bool enabled) {
  std::lock_guard lock(touchInterceptorMutex);
  if (enabled == touchInterceptorActive) {
    return;
  }
  if (enabled) {
    const Input_Result result =
        OH_Input_AddInputEventInterceptor(&touchInterceptorCallback, nullptr);
    touchInterceptorActive = (result == INPUT_SUCCESS);
    SDL_Log("HarmonyOS touch interceptor enable: result=%d active=%d",
            static_cast<int>(result), touchInterceptorActive ? 1 : 0);
  } else {
    const Input_Result result = OH_Input_RemoveInputEventInterceptor();
    touchInterceptorActive = false;
    SDL_Log("HarmonyOS touch interceptor remove: result=%d",
            static_cast<int>(result));
  }
}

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

void onHarmonyWindowCreated(SDL_Window *window) {
  if (!window) {
    return;
  }
  int w = 0;
  int h = 0;
  if (!SDL_GetWindowSizeInPixels(window, &w, &h) || w <= 0 || h <= 0) {
    SDL_GetWindowSize(window, &w, &h);
  }
  activeWindowId.store(SDL_GetWindowID(window), std::memory_order_relaxed);
  activeWindowWidth.store(w, std::memory_order_relaxed);
  activeWindowHeight.store(h, std::memory_order_relaxed);
}

void onHarmonyWindowResized(SDL_WindowID windowId, int width, int height) {
  if (windowId == 0 || width <= 0 || height <= 0) {
    return;
  }
  if (activeWindowId.load(std::memory_order_relaxed) == windowId) {
    activeWindowWidth.store(width, std::memory_order_relaxed);
    activeWindowHeight.store(height, std::memory_order_relaxed);
  }
}

void reportGameScene(GameScene scene) {
  setTouchInterceptorEnabled(scene == GameScene::Playing);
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
