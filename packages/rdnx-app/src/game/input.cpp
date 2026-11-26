#include "dnx/input.h"

#include "dnx/render.h"

#include <algorithm>

namespace dnx {
bool PointerInput::processEvent(const SDL_Event &event,
                                const Renderer &renderer) {
  auto converted = event;
  const auto windowId = SDL_GetWindowID(SDL_GetRenderWindow(renderer.handle()));
  Event pointerEvent;
  switch (event.type) {
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (event.button.windowID != windowId ||
        event.button.which == SDL_TOUCH_MOUSEID ||
        event.button.button != SDL_BUTTON_LEFT ||
        !SDL_ConvertEventToRenderCoordinates(renderer.handle(), &converted)) {
      return false;
    }
    pointerEvent = {{Source::Mouse, DeviceId{event.button.which}, {}},
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Phase::Down
                                                              : Phase::Up,
                    converted.button.x,
                    converted.button.y,
                    event.common.timestamp};
    break;
  case SDL_EVENT_MOUSE_MOTION:
    if (event.motion.windowID != windowId ||
        event.motion.which == SDL_TOUCH_MOUSEID ||
        !SDL_ConvertEventToRenderCoordinates(renderer.handle(), &converted)) {
      return false;
    }
    pointerEvent = {{Source::Mouse, DeviceId{event.motion.which}, {}},
                    Phase::Move,
                    converted.motion.x,
                    converted.motion.y,
                    event.common.timestamp};
    break;
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED:
    if (event.tfinger.windowID != windowId ||
        !SDL_ConvertEventToRenderCoordinates(renderer.handle(), &converted)) {
      return false;
    }
    pointerEvent = {{Source::Touch, DeviceId{event.tfinger.touchID},
                     FingerId{event.tfinger.fingerID}},
                    event.type == SDL_EVENT_FINGER_DOWN       ? Phase::Down
                    : event.type == SDL_EVENT_FINGER_MOTION   ? Phase::Move
                    : event.type == SDL_EVENT_FINGER_CANCELED ? Phase::Cancel
                                                              : Phase::Up,
                    converted.tfinger.x,
                    converted.tfinger.y,
                    event.common.timestamp};
    break;
  default:
    return false;
  }

  auto active = std::ranges::find(active_, pointerEvent.id, &Pointer::id);
  const Pointer position{pointerEvent.id, pointerEvent.x, pointerEvent.y};
  if (active == active_.end()) {
    if (pointerEvent.phase != Phase::Down) {
      return false;
    }
    active_.push_back(position);
  } else if (pointerEvent.phase == Phase::Up ||
             pointerEvent.phase == Phase::Cancel) {
    active_.erase(active);
  } else {
    *active = position;
  }
  events_.push_back(pointerEvent);
  return true;
}

void PointerInput::restoreFrame(std::span<const Event> events,
                                std::span<const Pointer> active,
                                Uint64 frameTime) {
  events_.assign(events.begin(), events.end());
  active_.assign(active.begin(), active.end());
  for (auto &event : events_) {
    event.timestamp = frameTime - std::min(frameTime, event.timestamp);
  }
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
