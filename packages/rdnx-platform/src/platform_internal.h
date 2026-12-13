#pragma once

#include <dnx/platform.h>
#include <dnx/window.h>

namespace dnx {
class Vfs;
}
namespace dnx::platform {
void initializeNativeProcess();
bool initializeVfs();
void mountDefaultResources(Vfs &vfs);
LifecycleEvent classifyLifecycleEvent(const SDL_Event &event);
} // namespace dnx::platform
