#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <dnx/ui/layout.h>

namespace dnx::ui {
ScrollController::~ScrollController() {
  if (bar_) {
    bar_->controller_ = nullptr;
  }
}

void ScrollController::setRange(float extent, float content) {
  extent_ = extent;
  maximum_ = std::max(0.f, content - extent);
  offset_ = std::min(offset_, maximum_);
}

bool ScrollController::scrollTo(float next) {
  if (!std::isfinite(next)) {
    return false;
  }
  next = std::clamp(next, 0.f, maximum_);
  if (next == offset_) {
    return false;
  }
  offset_ = next;
  owner_.invalidatePlacement();
  if (bar_) {
    bar_->invalidatePaint();
  }
  return true;
}

ScrollBar::ScrollBar(ScrollController &controller, Placement placement)
    : controller_(&controller),
      vertical_(controller.owner_.axis_ == Axis::Vertical),
      placement_(placement) {
  if (controller.bar_) {
    throw std::logic_error("Scroll bar already bound");
  }
  controller.bar_ = this;
}

ScrollBar::~ScrollBar() {
  if (controller_) {
    controller_->bar_ = nullptr;
  }
}

SizeHint ScrollBar::onMeasure(const Layout &l, Extent) {
  minThumb_ = l.style.minThumb;
  const float width = std::max(l.style.scrollWidth, l.style.minTouch);
  const auto size = vertical_ ? Extent{width, 0} : Extent{0, width};
  return {size, size};
}

bool ScrollBar::acceptsPoint(Point point) const {
  if (placement_ == Placement::Standalone) {
    return true;
  }
  if (!interactive()) {
    return false;
  }
  const auto t = thumb();
  return vertical_ ? point.y >= t.y && point.y < t.y + t.h
                   : point.x >= t.x && point.x < t.x + t.w;
}

bool ScrollBar::interactive() const {
  return controller_ && controller_->maximum() > 0;
}

bool ScrollBar::draggable(Axis axis) const {
  return interactive() && vertical_ == (axis == Axis::Vertical);
}

Rect ScrollBar::thumb() const {
  const auto b = bounds();
  const float length = vertical_ ? b.h : b.w;
  const float size =
      std::min(length, std::max(minThumb_, length * controller_->extent() /
                                               (controller_->maximum() +
                                                controller_->extent())));
  const float pos =
      (length - size) * controller_->offset() / controller_->maximum();
  return vertical_ ? Rect{b.x, b.y + pos, b.w, size}
                   : Rect{b.x + pos, b.y, size, b.h};
}

void ScrollBar::onDraw(render::Canvas &c, const Style &style) const {
  if (!interactive()) {
    return;
  }
  auto box = thumb();
  const float align = placement_ == Placement::Overlay ? 1.f : .5f;
  if (vertical_) {
    box.x += std::max(0.f, (box.w - style.scrollWidth) * align);
    box.w = std::min(box.w, style.scrollWidth);
  } else {
    box.y += std::max(0.f, (box.h - style.scrollWidth) * align);
    box.h = std::min(box.h, style.scrollWidth);
  }
  c.fillRect(box, pressed() || hovered() ? style.accent : style.thumb);
}

bool ScrollBar::scrollBy(float delta) {
  return controller_ && controller_->owner_.scrollBy(delta);
}

void ScrollBar::drag(Drag drag, Point p) {
  if (!interactive() || drag == Drag::Cancel) {
    return;
  }
  const auto b = bounds(), t = thumb();
  const float at = vertical_ ? p.y : p.x;
  const float length = vertical_ ? t.h : t.w;
  const float space = (vertical_ ? b.h : b.w) - length;
  if (space <= 0) {
    return;
  }
  if (drag == Drag::Begin) {
    grab_ = at - (vertical_ ? t.y : t.x);
    if (grab_ < 0 || grab_ > length) {
      grab_ = length / 2;
    }
  }
  controller_->scrollTo((at - (vertical_ ? b.y : b.x) - grab_) / space *
                        controller_->maximum());
}

ScrollView::ScrollView()
    : owned_(std::make_unique<Column>(Scroll::Enabled)), content_(*owned_),
      bar_(content_.scrollController(), ScrollBar::Placement::Overlay) {
  attach(content_);
  attach(bar_);
}

ScrollView::ScrollView(Column &content)
    : content_(content),
      bar_(content_.scrollController(), ScrollBar::Placement::Overlay) {
  attach(content_);
  attach(bar_);
}

SizeHint ScrollView::onMeasure(const Layout &l, Extent available) {
  barWidth_ = bar_.measure(l, available).preferred.width;
  return content_.measure(l, available);
}

void ScrollView::onArrange(const Layout &l, Rect area) {
  content_.arrange(l, area);
  const float width = std::min(barWidth_, area.w);
  bar_.arrange(l, {area.x + area.w - width, area.y, width, area.h});
}
} // namespace dnx::ui
