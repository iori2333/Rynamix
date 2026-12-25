#pragma once

#include <optional>
#include <string_view>

#include <SDL3/SDL.h>

namespace dnx::platform {
struct WindowMetrics {
  int width, height;
  int pixelWidth, pixelHeight;

  struct Position {
    float x, y;
  };

  Position toPixels(float x, float y) const {
    return {x * (float(pixelWidth) / width), y * (float(pixelHeight) / height)};
  }

  Position touchToWindow(float x, float y) const {
    return {x * width, y * height};
  }
};

std::optional<WindowMetrics> windowMetrics(SDL_Window *window);
SDL_Window *createWindow(std::string_view title, int width, int height);
#ifdef SDL_PLATFORM_OPENHARMONY
enum class GameScene {
  Ended = 0,
  Startup = 1,
  Menu = 4,
  Loading = 5,
  Playing = 7
};

void reportGameScene(GameScene scene);
bool waitForVSync();
#endif

} // namespace dnx::platform
