#include "dnx/input.h"

#include "dnx/render.h"

#include <algorithm>

namespace dnx {
namespace {

struct LogicalPoint {
  float x;
  float y;
};

LogicalPoint toLogical(float windowX, float windowY, SDL_Window *window,
                       const Renderer &renderer) {
  int windowWidth = 0;
  int windowHeight = 0;
  if (!SDL_GetWindowSize(window, &windowWidth, &windowHeight) ||
      windowWidth == 0 || windowHeight == 0) {
    return {};
  }
  return {windowX * renderer.logicalW() / windowWidth,
          windowY * renderer.logicalH() / windowHeight};
}

std::vector<PointerInput::Pointer>::iterator
findPointer(std::vector<PointerInput::Pointer> &pointers,
            const PointerInput::Id &id) {
  return std::ranges::find(pointers, id, &PointerInput::Pointer::id);
}

} // namespace

bool PointerInput::processEvent(const SDL_Event &event,
                                const Renderer &renderer) {
  if (event.type == SDL_EVENT_MOUSE_MOTION) {
    if (event.motion.which == SDL_TOUCH_MOUSEID) {
      return false;
    }
    const Id id{false, event.motion.which, 0};
    const auto pointer = findPointer(active_, id);
    if (pointer == active_.end()) {
      return false;
    }
    const auto position =
        toLogical(event.motion.x, event.motion.y,
                  SDL_GetWindowFromID(event.motion.windowID), renderer);
    pointer->x = position.x;
    pointer->y = position.y;
    events_.push_back({id, Phase::Move, position.x, position.y});
    return true;
  }

  if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
      event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
    if (event.button.which == SDL_TOUCH_MOUSEID ||
        event.button.button != SDL_BUTTON_LEFT) {
      return false;
    }
    const Id id{false, event.button.which, 0};
    const Phase phase =
        event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Phase::Down : Phase::Up;
    const auto position =
        toLogical(event.button.x, event.button.y,
                  SDL_GetWindowFromID(event.button.windowID), renderer);
    if (phase == Phase::Down) {
      const auto pointer = findPointer(active_, id);
      if (pointer == active_.end()) {
        active_.push_back({id, position.x, position.y});
      } else {
        pointer->x = position.x;
        pointer->y = position.y;
      }
    } else {
      const auto pointer = findPointer(active_, id);
      if (pointer == active_.end()) {
        return false;
      }
      active_.erase(pointer);
    }
    events_.push_back({id, phase, position.x, position.y});
    return true;
  }

  if (event.type != SDL_EVENT_FINGER_DOWN &&
      event.type != SDL_EVENT_FINGER_MOTION &&
      event.type != SDL_EVENT_FINGER_UP) {
    return false;
  }

  SDL_Window *window = SDL_GetWindowFromID(event.tfinger.windowID);
  if (!window) {
    return false;
  }
  int windowWidth = 0;
  int windowHeight = 0;
  if (!SDL_GetWindowSize(window, &windowWidth, &windowHeight)) {
    return false;
  }
  const auto position =
      toLogical(event.tfinger.x * windowWidth, event.tfinger.y * windowHeight,
                window, renderer);
  const Id id{true, event.tfinger.touchID, event.tfinger.fingerID};
  const Phase phase = event.type == SDL_EVENT_FINGER_DOWN     ? Phase::Down
                      : event.type == SDL_EVENT_FINGER_MOTION ? Phase::Move
                                                              : Phase::Up;
  const auto pointer = findPointer(active_, id);
  if (phase == Phase::Down) {
    if (pointer == active_.end()) {
      active_.push_back({id, position.x, position.y});
    } else {
      pointer->x = position.x;
      pointer->y = position.y;
    }
  } else {
    if (pointer == active_.end()) {
      return false;
    }
    if (phase == Phase::Up) {
      active_.erase(pointer);
    } else {
      pointer->x = position.x;
      pointer->y = position.y;
    }
  }
  events_.push_back({id, phase, position.x, position.y});
  return true;
}

bool PointerInput::pressedInside(float x, float y, float width,
                                 float height) const {
  return std::ranges::any_of(events_, [&](const Event &event) {
    return event.phase == Phase::Down && event.x >= x && event.x < x + width &&
           event.y >= y && event.y < y + height;
  });
}

bool PointerInput::releasedInside(float x, float y, float width,
                                  float height) const {
  return std::ranges::any_of(events_, [&](const Event &event) {
    return event.phase == Phase::Up && event.x >= x && event.x < x + width &&
           event.y >= y && event.y < y + height;
  });
}

bool PointerInput::activeInside(float x, float y, float width,
                                float height) const {
  return std::ranges::any_of(active_, [&](const Pointer &pointer) {
    return pointer.x >= x && pointer.x < x + width && pointer.y >= y &&
           pointer.y < y + height;
  });
}

} // namespace dnx
