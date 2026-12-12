#pragma once
// Native integration for application startup, legacy ImGui and video interop.
// This include directory is private to consumers of the SDL adapter.
#include "dnx/render/device.h"
#include <SDL3/SDL.h>

namespace dnx::render::sdl3 {
std::unique_ptr<Device> open(SDL_Window &window, const std::string &driver,
                             Size logical);
SDL_Renderer *renderer(const Device &device);
SDL_Texture *texture(const Texture &image);
Texture upload(Device &device, SDL_Surface &surface);
Texture createVideoTexture(Device &device, Size size, SDL_PixelFormat format);
bool uploadVideo(Device &device, const Texture &image,
                 SDL_GPUTransferBuffer *transfer, const Uint8 *pixels,
                 int pitch, Uint32 uvOffset, SDL_PixelFormat format);
} // namespace dnx::render::sdl3
