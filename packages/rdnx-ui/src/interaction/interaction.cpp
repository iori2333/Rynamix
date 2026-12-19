#include <algorithm>
#include <cmath>

#include <dnx/ui/component.h>

namespace dnx::ui {
namespace {
float along(Point p, Axis axis) { return axis == Axis::Horizontal ? p.x : p.y; }

bool inside(Rect r, Point p) {
  return p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h;
}
} // namespace
void Context::forget(Component &node) {
  if (anchor_ == &node) {
    closePopup();
  }
  if (popup_ == &node) {
    popup_ = nullptr;
    popupOverlays_.clear();
    anchor_ = pendingReveal_ = nullptr;
  }
  if (hover_ == &node) {
    hover_ = nullptr;
  }
  if (pendingReveal_ == &node) {
    pendingReveal_ = nullptr;
  }
  const auto matches = [&](const OverlayEntry &entry) {
    return entry.node == &node;
  };
  std::erase_if(overlays_, matches);
  std::erase_if(popupOverlays_, matches);
  std::erase_if(topLayers_, matches);
  if (gesture_ == &node || capture_ == &node || pan_ == &node) {
    cancel();
  }
}

void Context::setInputEnabled(bool enabled) {
  inputEnabled_ = enabled;
  if (!enabled) {
    cancel();
    closePopup();
    setHover(nullptr);
  }
}

Component *Context::pick(Point point) const {
  if (!inputEnabled_ || !root_ || needsLayout()) {
    return nullptr;
  }
  return (popup_ ? popup_ : root_)->pick(point);
}

void Context::setHover(Component *target) {
  if (target == hover_) {
    return;
  }
  auto *old = std::exchange(hover_, target);
  if (old) {
    old->interactionChanged();
  }
  if (target) {
    target->interactionChanged();
  }
  invalidateAll();
}

void Context::hover(Point point) {
  auto *node = pick(point);
  while (node && !node->interactive()) {
    node = node->parent_;
  }
  setHover(node);
}

bool Context::hitTest(Point point) const {
  for (auto *target = pick(point); target; target = target->parent_) {
    if (target->interactive()) {
      return true;
    }
  }
  return false;
}

bool Context::press(Point point, double time) {
  if (!inputEnabled_ || capture_ || panning_) {
    return false;
  }

  setHover(nullptr);

  if (popup_ && !inside(popup_->bounds(), point)) {
    return closePopup();
  }

  // Touching a coasting list stops the fling. Keep tracking the same
  // contact so it can immediately start a new drag in either direction.
  suppressTap_ = velocity_ != 0;

  if (suppressTap_) {
    cancel();
  }

  auto *target = pick(point);
  gesture_ = target;
  origin_ = previous_ = point;
  lastTime_ = time;
  hold_ = 0;
  longPressFired_ = false;

  while (target && !target->interactive()) {
    target = target->parent_;
  }

  capture_ = target;

  if (target) {
    invalidateAll();
  }

  return suppressTap_ || target != nullptr;
}

void Context::move(Point point, double time) {
  if (!gesture_) {
    return;
  }

  if (!dragging_ && !panning_) {
    const float x = std::abs(point.x - origin_.x),
                y = std::abs(point.y - origin_.y);

    if (std::max(x, y) < 8) {
      return;
    }

    axis_ = x > y ? Axis::Horizontal : Axis::Vertical;
    hold_ = 0;

    if (capture_ && capture_->draggable(axis_)) {
      dragging_ = true;
      capture_->drag(Drag::Begin, origin_);
    } else {
      for (auto *node = gesture_; node; node = node->parent_) {
        if (node->scrolls(axis_)) {
          pan_ = node;
          break;
        }
      }

      capture_ = nullptr;
      invalidateAll();

      if (!pan_) {
        gesture_ = nullptr;
        return;
      }

      gesture_ = pan_;
      panning_ = true;
      setHover(nullptr);
    }
  }

  if (dragging_) {
    capture_->drag(Drag::Move, point);
  } else {
    const float delta = along(previous_, axis_) - along(point, axis_);

    if (delta != 0) {
      bool moved = false;
      for (auto *node = pan_; node; node = node->parent_) {
        if (node->scrolls(axis_) && node->scrollBy(delta)) {
          moved = true;
          break;
        }
      }
      const double dt = time - lastTime_;
      velocity_ = moved && dt > 0 && dt < .2
                      ? std::clamp(float(delta / dt), -6000.f, 6000.f)
                      : 0;
      lastTime_ = time;
    }
  }

  previous_ = point;
}

bool Context::release(Point point, double time) {
  if (!gesture_) {
    return false;
  }

  gesture_ = nullptr;
  auto *pressed = std::exchange(capture_, nullptr);

  if (panning_) {
    panning_ = false;
    if (time - lastTime_ > .09 || std::abs(velocity_) < 15) {
      cancel();
    }
    return true;
  }

  if (!pressed) {
    return false;
  }

  invalidateAll();

  if (std::exchange(dragging_, false)) {
    pressed->drag(Drag::End, point);
  } else if (std::exchange(longPressFired_, false)) {
    // Long press consumed the gesture; do not also activate the row.
  } else if (!suppressTap_ && !needsLayout() && inside(pressed->clip_, point)) {
    if (pressed->draggable(Axis::Horizontal) ||
        pressed->draggable(Axis::Vertical)) {
      pressed->drag(Drag::Begin, point);
      pressed->drag(Drag::End, point);
    } else {
      pressed->activate();
    }
  }

  return true;
}

void Context::cancel() {
  auto *captured = std::exchange(capture_, nullptr);
  gesture_ = pan_ = nullptr;
  panning_ = false;
  velocity_ = 0;
  hold_ = 0;
  longPressFired_ = false;
  if (captured) {
    invalidateAll();
  }
  if (std::exchange(dragging_, false) && captured) {
    captured->drag(Drag::Cancel, previous_);
  }
}

bool Context::scroll(Point point, float delta) {
  for (auto *node = pick(point); node; node = node->parent_) {
    if (node->scrollBy(delta)) {
      cancel();
      setHover(nullptr);
      return true;
    }
  }
  return false;
}

void Context::advance(float seconds) {
  if (seconds <= 0) {
    return;
  }
  if (capture_ && !dragging_ && !panning_ && !longPressFired_ &&
      capture_->longPressable()) {
    hold_ += seconds;
    if (hold_ >= .55f) {
      longPressFired_ = true;
      auto *target = capture_;
      target->longPress();
    }
  }
  if (!panning_ && pan_ && velocity_ != 0) {
    const float decay = std::exp(-8 * seconds);
    const float delta = velocity_ * (1 - decay) / 8;
    velocity_ *= decay;
    if (!pan_->scrollBy(delta) || std::abs(velocity_) < 15) {
      cancel();
    }
  }
  // A component can unregister itself on its final tick. The next component
  // then occupies the same slot, and the old vector iterator is invalid.
  for (std::size_t i = 0; i < animations_.size();) {
    auto *node = animations_[i];
    node->tick(seconds);
    if (i < animations_.size() && animations_[i] == node) {
      ++i;
    }
  }
}
} // namespace dnx::ui
