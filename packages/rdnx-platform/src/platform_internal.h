#pragma once

#include <dnx/platform.h>
#include <dnx/window.h>

#ifdef SDL_PLATFORM_OPENHARMONY
#include <cstdint>
#include <string>
#include <vector>

#include <napi/native_api.h>
#endif

namespace dnx {
class Vfs;
}
namespace dnx::platform {
void initializeNativeProcess();
bool initializeVfs();
void mountDefaultResources(Vfs &vfs);
LifecycleEvent classifyLifecycleEvent(const SDL_Event &event);
#ifdef SDL_PLATFORM_OPENHARMONY
void initHarmonyFilePickerNapi(napi_env env, napi_value exports);
bool startHarmonyZipPicker(std::uint64_t requestId, std::string &error);
void deliverHarmonyZipPickerResult(std::uint64_t requestId,
                                   std::vector<std::string> files,
                                   std::string error);
void cleanupHarmonyZipPickerFiles(std::span<const std::string> files);
void onHarmonyWindowCreated(SDL_Window *window);
void onHarmonyWindowResized(SDL_WindowID windowId, int width, int height);
#endif
} // namespace dnx::platform
