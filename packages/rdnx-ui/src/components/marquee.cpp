#include <algorithm>
#include <cmath>
#include <format>

#include <dnx/ui/controls.h>

namespace dnx::ui {
void MarqueeLabel::reset() {
  offset_ = elapsed_ = 0;
  overlayPainted_ = false;
  invalidatePaint();
}

void MarqueeLabel::setText(std::string_view text) {
  if (text_ == text) {
    return;
  }
  text_ = text;
  reset();
  invalidate();
}

void MarqueeLabel::setActive(bool active) {
  if (active_ == active) {
    return;
  }
  active_ = active;
  interactionChanged();
}

void MarqueeLabel::interactionChanged() {
  bool run =
      active_ && overflow_ && visibleBounds().w > 0 && visibleBounds().h > 0;
  animate(run);
  if (!run && (offset_ != 0 || elapsed_ != 0)) {
    reset();
  }
}

SizeHint MarqueeLabel::onMeasure(const Layout &l, Extent) {
  limit_ = -1;
  // A single-line field reserves its line even when the value is absent.
  const float size = l.style.size(role_);
  if (text_.empty() && !l.style.font(role_).valid()) {
    width_ = 0;
    height_ = size;
    return {{0, size}, {0, size}};
  }
  const auto m =
      l.measureText({text_, l.style.font(role_), l.style.primary}, size);
  width_ = m.width;
  height_ = Style::lineHeight(role_, m);
  return {{width_, height_}, {0, height_}};
}

void MarqueeLabel::onArrange(const Layout &l, Rect area) {
  // Compare in the same logical units as measure(). Pixel snapping can
  // otherwise make a label allocated its exact advance appear to overflow.
  const auto width = area.w;

  if (limit_ != width) {
    limit_ = width;
    overflow_ = width_ > width && width > 0;
    preview_.clear();
    reset();

    if (overflow_) {
      // String precision bounds the prefix in display columns. Actual pixel
      // width, including the ellipsis, comes from the current font.
      std::size_t lo = 0, hi = text_.size();

      while (lo <= hi) {
        const auto mid = lo + (hi - lo) / 2;
        auto trial = std::format("{:.{}}…", text_, mid);
        if (l.measureText({trial, l.style.font(role_), l.style.primary},
                          l.style.size(role_))
                .width <= width) {
          preview_ = std::move(trial);
          lo = mid + 1;
        } else if (!mid) {
          break;
        } else {
          hi = mid - 1;
        }
      }

      if (preview_.empty()) {
        preview_ = text_;
      }
    }
  }

  interactionChanged();
}

void MarqueeLabel::tick(float dt) {
  constexpr float speed = 66, hold = .9f;
  const float distance = width_ - limit_;
  elapsed_ = std::fmod(elapsed_ + dt, hold * 2 + distance / speed);
  const float next = std::clamp((elapsed_ - hold) * speed, 0.f, distance);
  if (next != offset_) {
    offset_ = next;

    if (!overlayPainted_ || offset_ == 0) {
      invalidatePaint();
    }
  }
}

void MarqueeLabel::onDraw(render::Canvas &c, const Style &style) const {
  const auto b = bounds();
  const float spare = std::max(0.f, b.w - width_);
  const float x = b.x - offset_ +
                  spare * (align_ == Align::Center ? .5f
                           : align_ == Align::End  ? 1.f
                                                   : 0);
  const auto ink = color_.value_or(style.primary);
  c.text({x, b.y + (b.h - height_) / 2},
         {offset_ > 0 ? std::string_view(text_) : preview(), style.font(role_),
          ink});
}

void MarqueeLabel::drawOverlay(render::Canvas &c, const Style &style,
                               float opacity) const {
  const auto b = bounds();
  const float spare = std::max(0.f, b.w - width_);
  const float x = b.x - offset_ +
                  spare * (align_ == Align::Center ? .5f
                           : align_ == Align::End  ? 1.f
                                                   : 0);
  auto ink = color_.value_or(style.primary);
  ink.a *= opacity;
  c.text({x, b.y + (b.h - height_) / 2}, {text_, style.font(role_), ink});
}
} // namespace dnx::ui
