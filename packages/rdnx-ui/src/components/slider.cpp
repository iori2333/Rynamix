#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

#include <dnx/ui/controls.h>

namespace dnx::ui {
Slider::Slider(float low, float high, float step)
    : low_(low), high_(high), step_(step), value_(low) {
  if (!(high > low && step > 0)) {
    throw std::invalid_argument("Invalid slider range");
  }
  update(low);
}

void Slider::setValue(float value) {
  if (!editing_ && value != value_) {
    update(value);
  }
}

void Slider::setFormat(std::function<std::string(float)> format) {
  format_ = std::move(format);
  update(value_);
}

void Slider::update(float value) {
  value_ = std::clamp(value, low_, high_);
  metrics_.reset();
  text_ = format_                   ? format_(value_)
          : low_ == 0 && high_ == 1 ? std::format("{:.0f}%", value_ * 100)
                                    : std::format("{:.2f}", value_);
  invalidatePaint();
}

SizeHint Slider::onMeasure(const Layout &l, Extent available) {
  metrics_.reset();
  const float h = std::max(l.style.minTouch, l.style.controlHeight);
  return {{available.width, h}, {h, h}};
}

void Slider::onDraw(render::Canvas &c, const Style &s) const {
  const auto b = bounds();
  const auto visual =
      s.buttonVisual({enabled(), pressed(), false, hovered(), false});
  if (visual.background.a > 0) {
    c.fillRect(b, visual.background);
  }
  const float w = std::min(b.w, s.minThumb);
  const float x = b.x + (b.w - w) * (value_ - low_) / (high_ - low_);
  const Rect thumb{x, b.y, w, b.h};
  c.fillRect(thumb, s.selected);
  s.drawUnderline(c, thumb);
  const render::TextRun run{text_, s.font(TextSize::Body), visual.icon};
  if (!metrics_) {
    metrics_ = c.measure(run);
  }
  const auto &metrics = *metrics_;
  c.text({b.x + (b.w - metrics.width) / 2,
          b.y + (b.h - Style::lineHeight(TextSize::Body, metrics)) / 2},
         run);
}

void Slider::drag(Drag phase, Point p) {
  if (phase == Drag::Begin) {
    original_ = value_;
    editing_ = true;
  }

  if (!editing_) {
    return;
  }

  if (phase == Drag::Cancel) {
    editing_ = false;
    update(original_);
    if (onEdit) {
      onEdit({value_, EditPhase::Cancel});
    }
    return;
  }

  auto b = bounds();
  const float w = std::min(context()->style().minThumb, b.w / 2);
  const auto fraction =
      std::clamp((p.x - b.x - w / 2) / std::max(1.f, b.w - w), 0.f, 1.f);
  const float next =
      low_ + std::round(fraction * (high_ - low_) / step_) * step_;

  if (next != value_) {
    update(next);
    if (onEdit) {
      onEdit({value_, EditPhase::Preview});
    }
  }

  if (phase == Drag::End) {
    editing_ = false;
    if (onEdit) {
      onEdit({value_, EditPhase::Commit});
    }
  }
}
} // namespace dnx::ui
