#pragma once

#include <SDL3/SDL.h>

#include <dnx/render/device.h>
#include "timing/frame_pacer.h"

namespace dnx::render::detail {
struct Backend {
  SDL_Surface *surface = nullptr;
  SDL_Renderer *renderer = nullptr;
  Size logical{}, output{};
  FramePacer pacer;
  std::function<bool()> vsyncWait;
  bool software = false;
  // Non-owning. Textures can outlive the rendering device.
  std::vector<Image *> images;
  std::vector<SDL_Texture *> targets;
  std::vector<SDL_Vertex> vertices;
  std::vector<int> indices;
  ~Backend();
  static std::unique_ptr<Device> create(SDL_Renderer *renderer, Size logical,
                                        SDL_Surface *surface = nullptr);
  static Backend &get(const Device &device) { return *device.backend_; }
  static Texture adopt(Device &device, SDL_Texture *texture);
  static SDL_Texture *native(const TextureView &view,
                             const Backend *owner = nullptr);
};

struct Image {
  Backend *owner = nullptr;
  std::size_t slot = 0;
  SDL_Texture *texture = nullptr;
  ~Image();
};

inline SDL_FColor color(Color c) { return {c.r, c.g, c.b, c.a}; }
inline SDL_FRect rect(Rect r) { return {r.x, r.y, r.w, r.h}; }
} // namespace dnx::render::detail
