#pragma once
#include "dnx/render.h"
#include <array>
#include <cstdint>
#include <imgui.h>
#include <vector>

struct ImGuiContext;

namespace dnx {
class App;
class Interface {
public:
  void init(Renderer &renderer);
  void shutdown();
  void processEvent(const SDL_Event &event);
  bool capturesKeyboard() const;
  void beginFrame();
  void drawNavigation(App &app);
  void endFrame(Renderer &renderer);

private:
  std::array<std::vector<std::uint8_t>, 2> fontData_;
  ImGuiContext *context_ = nullptr;
  SDL_Window *window_ = nullptr;
  float scale_ = 1;
  ImGuiStyle baseStyle_;
};
} // namespace dnx
