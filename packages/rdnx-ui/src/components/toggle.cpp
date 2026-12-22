#include <algorithm>
#include <cmath>

#include <dnx/ui/card.h>
#include <dnx/ui/controls.h>

namespace dnx::ui {
namespace {
constexpr float trackWidth = 84.f;
constexpr float trackHeight = 38.f;
constexpr float trackBorder = 2.f;
constexpr float thumbInset = 5.f;
constexpr float thumbWidth = 32.f;
constexpr float toggleDuration = .14f;

render::Color lerpColor(render::Color a, render::Color b, float t) {
  return {std::lerp(a.r, b.r, t), std::lerp(a.g, b.g, t),
          std::lerp(a.b, b.b, t), std::lerp(a.a, b.a, t)};
}
} // namespace

Toggle::Toggle() { attach(label_); }

void Toggle::setText(std::string_view text) { label_.setText(text); }

void Toggle::setChecked(bool checked) {
  if (initialized_ && checked_ == checked) {
    return;
  }
  checked_ = checked;
  if (!initialized_ || !context()) {
    initialized_ = true;
    position_ = checked_ ? 1.f : 0.f;
    animate(false);
    invalidatePaint();
    return;
  }
  animate(true);
  invalidatePaint();
}

void Toggle::activate() {
  checked_ = !checked_;
  initialized_ = true;
  animate(true);
  invalidatePaint();
  if (onChange) {
    onChange(checked_);
  }
}

void Toggle::tick(float seconds) {
  const float target = checked_ ? 1.f : 0.f;
  const float step = std::max(0.f, seconds) / toggleDuration;
  if (position_ < target) {
    position_ = std::min(target, position_ + step);
  } else if (position_ > target) {
    position_ = std::max(target, position_ - step);
  }
  if (position_ == target) {
    animate(false);
  }
  invalidatePaint();
}

SizeHint Toggle::onMeasure(const Layout &layout, Extent available) {
  const auto &style = layout.style;
  if (enabled()) {
    label_.clearColor();
  } else {
    label_.setColor(style.disabled);
  }
  const float size = std::max(style.controlHeight, style.minTouch);
  if (label_.text().empty()) {
    const float width = std::max(trackWidth, size);
    return {{width, size}, {width, size}};
  }
  const float padding = std::min(style.buttonPadding, available.width / 4);
  const float trailing = trackWidth + style.gap;
  const auto content = label_.measure(
      layout, {std::max(0.f, available.width - 2 * padding - trailing),
               available.height});
  const float height = std::max(size, content.preferred.height);
  return {{std::max(size, content.preferred.width + 2 * padding + trailing),
           height},
          {size, height}};
}

void Toggle::onArrange(const Layout &layout, Rect area) {
  if (label_.text().empty()) {
    label_.arrange(layout, {area.x, area.y, 0, 0});
    return;
  }
  const auto &style = layout.style;
  const float padding = std::min(style.buttonPadding, area.w / 4);
  const float trailing = trackWidth + style.gap;
  label_.arrange(layout,
                 {area.x + padding, area.y,
                  std::max(0.f, area.w - 2 * padding - trailing), area.h});
}

void Toggle::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const bool labeled = !label_.text().empty();
  if (labeled) {
    const auto visual =
        style.buttonVisual({enabled(), pressed(), false, hovered(), false});
    if (visual.background.a > 0) {
      canvas.fillRect(b, visual.background);
    }
  }

  const float t = position_ * position_ * (3.f - 2.f * position_);
  const float padding = labeled ? std::min(style.buttonPadding, b.w / 4) : 0.f;
  const float tw = std::min(trackWidth, std::max(0.f, b.w - 2 * padding));
  const float th = std::min(trackHeight, b.h);
  const Rect track{
      labeled ? b.x + b.w - padding - tw : b.x + (b.w - tw) / 2,
      b.y + (b.h - th) / 2,
      tw,
      th,
  };

  render::Color trackFill, borderColor, thumbColor;
  if (!enabled()) {
    trackFill = style.track;
    borderColor = opacity(style.disabled, .4f);
    thumbColor = style.disabled;
  } else {
    const auto offBorder =
        hovered() || pressed() ? style.muted : opacity(style.muted, .45f);
    trackFill = lerpColor(style.track, style.selected, t);
    borderColor = lerpColor(offBorder, style.accent, t);
    thumbColor = lerpColor(style.muted, style.primary, t);
  }

  Card{trackFill, borderColor, trackBorder}.draw(canvas, track);

  const float inset = std::min(thumbInset, th / 4);
  const float thumbH = std::max(0.f, th - 2 * inset);
  const float thumbW = std::min(thumbWidth, std::max(0.f, tw - 2 * inset));
  const float thumbX = track.x + inset + (tw - 2 * inset - thumbW) * t;
  if (thumbW > 0 && thumbH > 0) {
    canvas.fillRect({thumbX, track.y + inset, thumbW, thumbH}, thumbColor);
  }
}
} // namespace dnx::ui
