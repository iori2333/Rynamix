#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <imgui.h>
#include <vector>

struct ImGuiWindow;

namespace dnx::ui {
class TouchUi {
public:
  bool processEvent(const SDL_Event &event, SDL_Window *window);
  void beginFrame(float dt);
  void endFrame();
  void cancel();

  // A horizontal drag starting on this item edits it. A vertical drag
  // starting at the same position scrolls its enclosing window.
  void horizontalItem();

private:
  enum class Gesture { Idle, Pending, Scroll, Slide, Canceled };
  struct Item {
    ImGuiWindow *window;
    ImVec2 min;
    ImVec2 max;
  };

  void down(ImVec2 position, std::uint64_t timestamp);
  void move(ImVec2 position, std::uint64_t timestamp);
  void up(ImVec2 position, std::uint64_t timestamp);
  void stopScroll();
  void scrollBy(float delta);

  std::vector<Item> items_;
  std::vector<Item> nextItems_;
  Gesture gesture_ = Gesture::Idle;
  ImGuiWindow *pressedWindow_ = nullptr;
  ImGuiWindow *scrollWindow_ = nullptr;
  ImVec2 origin_{}, previous_{};
  std::uint64_t previousTime_ = 0, lastDragTime_ = 0;
  SDL_TouchID touch_ = 0;
  SDL_FingerID finger_ = 0;
  float scroll_ = 0, velocity_ = 0;
  bool horizontal_ = false, tapAllowed_ = false;
};
} // namespace dnx::ui
