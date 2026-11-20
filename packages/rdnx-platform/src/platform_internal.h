#pragma once
#include "dnx/platform.h"

namespace dnx {
class Vfs;
}
namespace dnx::platform {
void initializeNativeProcess();
std::filesystem::path desktopResourceSource();
std::filesystem::path desktopMusicPackagesDirectory();
bool initializeVfs();
void mountDefaultResources(Vfs &vfs);
SDL_Window *createDesktopWindow(std::string_view title, int width, int height);
LifecycleEvent classifyLifecycleEvent(const SDL_Event &event);
} // namespace dnx::platform
