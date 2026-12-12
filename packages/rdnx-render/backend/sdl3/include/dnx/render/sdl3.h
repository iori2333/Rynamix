#pragma once
// Native integration for application startup, legacy ImGui and backend tests.
// This include directory is private to consumers of the SDL adapter.
#include "dnx/render/device.h"
#include <SDL3/SDL.h>

namespace dnx::render::sdl3 {
std::unique_ptr<Device> open(SDL_Window &window, const std::string &driver,
                             Size logical);
SDL_Renderer *renderer(const Device &device);
SDL_Texture *texture(const Texture &image);
} // namespace dnx::render::sdl3
