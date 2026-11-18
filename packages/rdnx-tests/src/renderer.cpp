#include "dnx/render.h"

#include <SDL3/SDL.h>
#include <algorithm>
#include <memory>
#include <print>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>
makeWindow(const char *title) {
  return {SDL_CreateWindow(title, 320, 180, SDL_WINDOW_HIDDEN),
          SDL_DestroyWindow};
}
} // namespace

int main() try {
  using namespace dnx;
  expect(SDL_Init(SDL_INIT_VIDEO), "video initializes");
  const auto drivers = Renderer::availableDrivers();
  expect(!drivers.empty(), "SDL enumerates at least one render driver");

  for (const auto &driver : drivers) {
    auto window = makeWindow("renderer driver");
    Renderer renderer;
    expect(renderer.init(window.get(), 320, 180, driver),
           "each advertised driver either initializes or falls back safely");
    expect(!renderer.driverName().empty(), "fallback reports an active driver");
    renderer.shutdown();
  }

  {
    auto window = makeWindow("renderer fallback");
    Renderer renderer;
    expect(renderer.init(window.get(), 320, 180, "not-a-real-driver"),
           "unknown renderer selection falls back to auto");
    expect(!renderer.driverName().empty(),
           "renderer fallback ends with a usable driver");
    renderer.shutdown();
  }

  SDL_Quit();
  std::println("renderer driver selection and auto fallback checks passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "renderer checks failed: {}", error.what());
  return 1;
}
