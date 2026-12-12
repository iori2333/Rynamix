#include "dnx/input.h"

#include "dnx/render.h"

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

  return push(pointerEvent);
}
} // namespace dnx
