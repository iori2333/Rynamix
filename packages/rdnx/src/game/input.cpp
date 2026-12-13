#include <dnx/input.h>
#include <dnx/render.h>
#include <dnx/window.h>

namespace dnx {
std::optional<PointerFrame::Event> logicalPointer(const SDL_Event &event,
                                                  const Renderer &renderer) {
  using Source = PointerFrame::Source;
  using DeviceId = PointerFrame::DeviceId;
  using FingerId = PointerFrame::FingerId;
  using Phase = PointerFrame::Phase;
  const auto windowId = SDL_GetWindowID(renderer.window());
  PointerFrame::Event pointerEvent;

  switch (event.type) {
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (event.button.windowID != windowId ||
        event.button.which == SDL_TOUCH_MOUSEID ||
        event.button.button != SDL_BUTTON_LEFT) {
      return std::nullopt;
    }
    pointerEvent = {{Source::Mouse, DeviceId{event.button.which}, {}},
                    event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Phase::Down
                                                              : Phase::Up,
                    event.button.x,
                    event.button.y,
                    event.common.timestamp};
    break;
  case SDL_EVENT_MOUSE_MOTION:
    if (event.motion.windowID != windowId ||
        event.motion.which == SDL_TOUCH_MOUSEID) {
      return std::nullopt;
    }
    pointerEvent = {{Source::Mouse, DeviceId{event.motion.which}, {}},
                    Phase::Move,
                    event.motion.x,
                    event.motion.y,
                    event.common.timestamp};
    break;
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED:
    if (event.tfinger.windowID != windowId) {
      return std::nullopt;
    }
    pointerEvent = {{Source::Touch, DeviceId{event.tfinger.touchID},
                     FingerId{event.tfinger.fingerID}},
                    event.type == SDL_EVENT_FINGER_DOWN       ? Phase::Down
                    : event.type == SDL_EVENT_FINGER_MOTION   ? Phase::Move
                    : event.type == SDL_EVENT_FINGER_CANCELED ? Phase::Cancel
                                                              : Phase::Up,
                    event.tfinger.x,
                    event.tfinger.y,
                    event.common.timestamp};
    break;
  default:
    return std::nullopt;
  }

  const auto size = platform::windowMetrics(renderer.window());
  const auto viewport = renderer.viewport();

  if (!size || !viewport.valid()) {
    return std::nullopt;
  }

  if (pointerEvent.id.source == Source::Touch) {
    const auto point = size->touchToWindow(pointerEvent.x, pointerEvent.y);
    pointerEvent.x = point.x;
    pointerEvent.y = point.y;
  }

  // Leave positions outside the letterbox unclamped for drag and release.
  const auto pixel = size->toPixels(pointerEvent.x, pointerEvent.y);
  const auto logical = viewport.toLogical({pixel.x, pixel.y});
  pointerEvent.x = logical.x;
  pointerEvent.y = logical.y;
  return pointerEvent;
}
} // namespace dnx
