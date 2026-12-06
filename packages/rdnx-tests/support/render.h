#pragma once
#include "dnx/render.h"
#include "runtime.h"
#include <cstring>
#include <vector>
namespace test {
// Renderer owns its SDL window; never wrap that same pointer in another owner.
class RenderFixture {
  SdlRuntime runtime{SDL_INIT_VIDEO};

public:
  dnx::Renderer renderer;
  explicit RenderFixture(int width = 640, int height = 360,
                         int logicalWidth = 1280, int logicalHeight = 720,
                         const std::string &driver = "auto") {
    auto *window =
        SDL_CreateWindow("render contract", width, height, SDL_WINDOW_HIDDEN);
    expect(window != nullptr, SDL_GetError());
    try {
      expect(renderer.init(window, logicalWidth, logicalHeight, driver),
             SDL_GetError());
    } catch (...) {
      renderer.shutdown();
      throw;
    }
  }
  RenderFixture(const RenderFixture &) = delete;
  RenderFixture &operator=(const RenderFixture &) = delete;
  ~RenderFixture() { renderer.shutdown(); }
};
inline std::vector<Uint8> pixels(dnx::Renderer &renderer) {
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
      SDL_RenderReadPixels(renderer.handle(), nullptr), SDL_DestroySurface);
  expect(surface != nullptr, "frame reads back");
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> rgba(
      SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_RGBA32),
      SDL_DestroySurface);
  expect(rgba != nullptr, "frame converts to RGBA");
  std::vector<Uint8> result(static_cast<std::size_t>(rgba->w) * rgba->h * 4);
  for (int y = 0; y < rgba->h; ++y) {
    std::memcpy(result.data() + static_cast<std::size_t>(y) * rgba->w * 4,
                static_cast<const Uint8 *>(rgba->pixels) + y * rgba->pitch,
                static_cast<std::size_t>(rgba->w) * 4);
  }
  return result;
}
} // namespace test
