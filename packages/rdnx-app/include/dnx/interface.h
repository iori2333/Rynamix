#pragma once
#include "dnx/icons.h"
#include "dnx/render.h"
#include "dnx/touch_ui.h"
#include <array>
#include <cstdint>
#include <imgui.h>
#include <optional>
#include <vector>

struct ImGuiContext;

namespace dnx {
class App;
struct Theme;
class Interface {
public:
  void init(Renderer &renderer);
  void useTheme(Renderer &renderer, const Theme &theme);
  void shutdown();
  void processEvent(const SDL_Event &event);
  void beginFrame();
  void drawNavigation(App &app);
  bool navigationContains(float x, float y) const;
  void endFrame(Renderer &renderer);
  ui::TouchUi &touch() { return touch_; }

private:
  struct LoadedFont {
    std::shared_ptr<ResourceBytes> data;
    render::Font face;
  };
  std::array<LoadedFont, 2> fonts_;
  std::optional<ui::IconCache> icons_;
  std::array<ResourceId, 2> fontPaths_;
  ImGuiContext *context_ = nullptr;
  SDL_Window *window_ = nullptr;
  float scale_ = 1;
  ImGuiStyle baseStyle_;
  SDL_FRect navigationBounds_{};
  ui::TouchUi touch_;
};
} // namespace dnx
