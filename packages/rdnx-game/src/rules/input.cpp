#include <algorithm>

#include <dnx/game/input.h>

namespace dnx {
bool PointerFrame::push(Event pointerEvent) {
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

void PointerFrame::restoreFrame(std::span<const Event> events,
                                std::span<const Pointer> active,
                                std::uint64_t frameTime) {
  events_.assign(events.begin(), events.end());
  active_.assign(active.begin(), active.end());
  for (auto &event : events_) {
    event.timestamp = frameTime - std::min(frameTime, event.timestamp);
  }
}

bool PointerFrame::pressedInside(float x, float y, float width,
                                 float height) const {
  return std::ranges::any_of(events_, [&](const Event &event) {
    return event.phase == Phase::Down && event.x >= x && event.x < x + width &&
           event.y >= y && event.y < y + height;
  });
}

bool PointerFrame::releasedInside(float x, float y, float width,
                                  float height) const {
  return std::ranges::any_of(events_, [&](const Event &event) {
    return event.phase == Phase::Up && event.x >= x && event.x < x + width &&
           event.y >= y && event.y < y + height;
  });
}

bool PointerFrame::activeInside(float x, float y, float width,
                                float height) const {
  return std::ranges::any_of(active_, [&](const Pointer &pointer) {
    return pointer.x >= x && pointer.x < x + width && pointer.y >= y &&
           pointer.y < y + height;
  });
}

} // namespace dnx
