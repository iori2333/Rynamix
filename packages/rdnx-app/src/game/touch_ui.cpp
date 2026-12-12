#include "dnx/touch_ui.h"
#include "dnx/ui.h"
#include "dnx/window.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <imgui_internal.h>

namespace dnx::ui {
namespace {
ImGuiWindow *windowAt(ImVec2 point) {
  // SDL events arrive between frames, when Active describes what was drawn.
  const auto &gui = *ImGui::GetCurrentContext();
  for (int i = gui.Windows.Size - 1; i >= 0; --i) {
    auto *window = gui.Windows[i];
    if (window->Active && !window->Hidden &&
        !(window->Flags & ImGuiWindowFlags_NoMouseInputs) &&
        window->OuterRectClipped.ContainsWithPad(point,
                                                 gui.Style.TouchExtraPadding)) {
      return window;
    }
  }
  return nullptr;
}

ImGuiWindow *scrollable(ImGuiWindow *window) {
  for (auto *candidate = window; candidate;
       candidate = candidate->ParentWindow) {
    if (candidate->ScrollMax.y > 0 &&
        !(candidate->Flags & ImGuiWindowFlags_NoScrollWithMouse)) {
      return candidate;
    }
    if (!(candidate->Flags & ImGuiWindowFlags_ChildWindow)) {
      break;
    }
  }
  return nullptr;
}

void pointerAt(ImVec2 point) {
  auto &io = ImGui::GetIO();
  io.AddMouseSourceEvent(ImGuiMouseSource_TouchScreen);
  io.AddMousePosEvent(point.x, point.y);
}

void pointerButton(ImVec2 point, bool pressed) {
  pointerAt(point);
  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, pressed);
}
} // namespace

bool TouchUi::processEvent(const SDL_Event &event, SDL_Window *window) {
  switch (event.type) {
  case SDL_EVENT_WINDOW_FOCUS_LOST:
  case SDL_EVENT_WINDOW_RESIZED:
    cancel();
    return false;
  case SDL_EVENT_MOUSE_WHEEL:
    stopScroll();
    return false;
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED: {
    if (event.tfinger.windowID != SDL_GetWindowID(window)) {
      return true;
    }
    const auto timestamp = event.common.timestamp;
    const auto &touch = event.tfinger;
    const auto size = platform::windowMetrics(window);
    if (!size) {
      cancel();
      return true;
    }
    const auto position = size->touchToWindow(touch.x, touch.y);
    const ImVec2 point{position.x, position.y};
    if (event.type == SDL_EVENT_FINGER_DOWN && gesture_ == Gesture::Idle) {
      touch_ = touch.touchID;
      finger_ = touch.fingerID;
      down(point, timestamp);
    } else if (touch_ == touch.touchID && finger_ == touch.fingerID) {
      if (event.type == SDL_EVENT_FINGER_MOTION) {
        move(point, timestamp);
      } else if (event.type == SDL_EVENT_FINGER_UP) {
        up(point, timestamp);
      } else if (event.type == SDL_EVENT_FINGER_CANCELED) {
        cancel();
      }
    }
    return true;
  }
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (event.button.which != SDL_TOUCH_MOUSEID ||
        event.button.button != SDL_BUTTON_LEFT) {
      stopScroll();
      return false;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        gesture_ == Gesture::Idle) {
      down({event.button.x, event.button.y}, event.common.timestamp);
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && finger_ == 0) {
      up({event.button.x, event.button.y}, event.common.timestamp);
    }
    return true;
  case SDL_EVENT_MOUSE_MOTION:
    if (event.motion.which != SDL_TOUCH_MOUSEID) {
      return false;
    }
    if (finger_ == 0) {
      move({event.motion.x, event.motion.y}, event.common.timestamp);
    }
    return true;
  default:
    return false;
  }
}

void TouchUi::down(ImVec2 point, std::uint64_t timestamp) {
  origin_ = previous_ = point;
  previousTime_ = lastDragTime_ = timestamp;
  pressedWindow_ = windowAt(point);
  const auto &popups = ImGui::GetCurrentContext()->OpenPopupStack;
  const auto *popup = popups.empty() ? nullptr : popups.back().Window;
  const bool insidePopup =
      !popup ||
      (pressedWindow_ && pressedWindow_->RootWindow == popup->RootWindow);
  auto *target = insidePopup ? scrollable(pressedWindow_) : nullptr;
  tapAllowed_ = !target || target != scrollWindow_ || velocity_ == 0;
  stopScroll();
  scrollWindow_ = target;
  if (target) {
    scroll_ = target->Scroll.y;
  }
  horizontal_ = std::ranges::any_of(items_, [&](const Item &item) {
    return item.window == pressedWindow_ &&
           ImRect(item.min, item.max).Contains(point);
  });
  gesture_ = Gesture::Pending;
}

void TouchUi::move(ImVec2 point, std::uint64_t timestamp) {
  if (gesture_ == Gesture::Idle || gesture_ == Gesture::Canceled) {
    return;
  }
  if (gesture_ == Gesture::Pending) {
    const float dx = point.x - origin_.x;
    const float dy = point.y - origin_.y;
    const float slop = std::max(unit(8), 4.f);
    if (std::max(std::abs(dx), std::abs(dy)) < slop) {
      return;
    }
    if (horizontal_ && std::abs(dx) > std::abs(dy)) {
      gesture_ = Gesture::Slide;
      pointerButton(origin_, true);
    } else if (scrollWindow_ && std::abs(dy) >= std::abs(dx)) {
      gesture_ = Gesture::Scroll;
    } else {
      gesture_ = Gesture::Canceled;
      return;
    }
  }
  if (gesture_ == Gesture::Slide) {
    pointerAt(point);
    return;
  }
  const float delta = previous_.y - point.y;
  scrollBy(delta);
  if (timestamp > previousTime_) {
    const auto deltaTime = std::chrono::nanoseconds(timestamp - previousTime_);
    const float elapsed = std::chrono::duration<float>(deltaTime).count();
    const float instant = std::clamp(delta / elapsed, -unit(6000), unit(6000));
    velocity_ =
        elapsed > .1f || velocity_ == 0
            ? instant
            : std::lerp(velocity_, instant, 1.f - std::exp(-elapsed / .035f));
  }
  if (delta != 0) {
    lastDragTime_ = timestamp;
  }
  previous_ = point;
  previousTime_ = timestamp;
}

void TouchUi::up(ImVec2 point, std::uint64_t timestamp) {
  if (gesture_ == Gesture::Pending && tapAllowed_ &&
      windowAt(point) == pressedWindow_) {
    const float slop = std::max(unit(8), 4.f);
    if (std::max(std::abs(point.x - origin_.x), std::abs(point.y - origin_.y)) <
        slop) {
      pointerButton(point, true);
      pointerButton(point, false);
    }
  } else if (gesture_ == Gesture::Slide) {
    pointerButton(point, false);
  }
  if (gesture_ != Gesture::Scroll ||
      (timestamp > lastDragTime_ &&
       std::chrono::nanoseconds(timestamp - lastDragTime_) >
           std::chrono::milliseconds(90))) {
    stopScroll();
  }
  gesture_ = Gesture::Idle;
  pressedWindow_ = nullptr;
  touch_ = finger_ = 0;
}

void TouchUi::scrollBy(float delta) {
  scroll_ = std::clamp(scroll_ + delta, 0.f, scrollWindow_->ScrollMax.y);
  ImGui::SetScrollY(scrollWindow_, scroll_);
}

void TouchUi::beginFrame(float dt) {
  if (gesture_ != Gesture::Idle || !scrollWindow_) {
    return;
  }
  if (!scrollWindow_->Active || std::abs(velocity_) < unit(15)) {
    stopScroll();
    return;
  }
  constexpr float damping = 7.f;
  const float decay = std::exp(-damping * std::min(dt, .05f));
  scrollBy(velocity_ * (1.f - decay) / damping);
  velocity_ *= decay;
  if (scroll_ == 0 || scroll_ >= scrollWindow_->ScrollMax.y) {
    stopScroll();
  }
}

void TouchUi::endFrame() {
  items_.swap(nextItems_);
  nextItems_.clear();
  const auto &io = ImGui::GetIO();
  if (io.MouseSource == ImGuiMouseSource_TouchScreen &&
      ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
    pointerAt({-FLT_MAX, -FLT_MAX});
  }
}

void TouchUi::horizontalItem() {
  if (ImGui::IsItemVisible()) {
    nextItems_.push_back({ImGui::GetCurrentWindow(), ImGui::GetItemRectMin(),
                          ImGui::GetItemRectMax()});
  }
}

void TouchUi::stopScroll() {
  velocity_ = 0;
  if (gesture_ != Gesture::Scroll) {
    scrollWindow_ = nullptr;
  }
}

void TouchUi::cancel() {
  if (gesture_ == Gesture::Slide) {
    pointerButton({-FLT_MAX, -FLT_MAX}, false);
  }
  gesture_ = Gesture::Idle;
  pressedWindow_ = nullptr;
  touch_ = finger_ = 0;
  stopScroll();
}
} // namespace dnx::ui
