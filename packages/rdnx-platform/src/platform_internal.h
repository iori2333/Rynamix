#pragma once
#include "dnx/platform.h"

namespace dnx::platform {
SDL_Window *createDesktopWindow(std::string_view title, int width, int height);
LifecycleEvent classifyLifecycleEvent(const SDL_Event &event);
} // namespace dnx::platform
