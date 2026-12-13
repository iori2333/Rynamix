#include <algorithm>

#include <dnx/ui/controls.h>

namespace dnx::ui {
void TextField::setHint(std::string_view hint) {
  hint_ = hint;
  invalidatePaint();
}

void TextField::setText(std::string_view text) {
  if (value_ == text) {
    return;
  }
  value_ = text;
  composition_.clear();
  invalidatePaint();
}

void TextField::activate() {
  focused_ = true;
  invalidatePaint();
}

void TextField::blur() {
  if (!focused_) {
    return;
  }
  focused_ = false;
  composition_.clear();
  invalidatePaint();
}

void TextField::compose(std::string_view text) {
  if (!focused_ || text == composition_) {
    return;
  }
  composition_ = text;
  invalidatePaint();
}

void TextField::insert(std::string_view text) {
  if (!focused_) {
    return;
  }
  compose({});
  const auto before = value_.size();
  for (char c : text) {
    if (static_cast<unsigned char>(c) >= 32) {
      value_.push_back(c);
    }
  }
  if (before == value_.size()) {
    return;
  }
  invalidatePaint();
  if (onChange) {
    onChange();
  }
}

void TextField::eraseBackward() {
  if (!focused_ || !composition_.empty() || value_.empty()) {
    return;
  }
  auto i = value_.size() - 1;
  while (i && (value_[i] & 0xc0) == 0x80) {
    --i;
  }
  value_.resize(i);
  invalidatePaint();
  if (onChange) {
    onChange();
  }
}

void TextField::clear() {
  if (!composition_.empty()) {
    compose({});
    return;
  }
  if (value_.empty()) {
    return;
  }
  setText({});
  if (onChange) {
    onChange();
  }
}

SizeHint TextField::onMeasure(const Layout &l, Extent e) {
  const float h = std::max(l.style.minTouch, l.style.controlHeight);
  return {{e.width, h}, {h, h}};
}

void TextField::onDraw(render::Canvas &c, const Style &s) const {
  auto b = bounds();
  c.fillRect(b, focused_ || hovered() ? s.hover : s.button);

  if (focused_) {
    s.drawUnderline(c, b);
  }

  const auto font = s.font(TextSize::Body);
  const auto metrics = c.measure({value_, font});
  const float preedit = c.measure({composition_, font}).width;
  const float y = b.y + (b.h - Style::lineHeight(TextSize::Body, metrics)) / 2;
  b.x += s.buttonPadding;
  b.w = std::max(0.f, b.w - 2 * s.buttonPadding);
  auto clip = c.clip(b);
  float x = b.x + std::min(0.f, b.w - metrics.width - preedit - 3);

  if (value_.empty() && composition_.empty()) {
    c.text({b.x, y}, {hint_, font, s.muted});
  } else {
    c.text({x, y}, {value_, font, s.primary});
  }

  if (!focused_) {
    return;
  }

  x += metrics.width;

  if (!composition_.empty()) {
    c.text({x, y}, {composition_, font, s.accent});
  }

  const float h = Style::size(TextSize::Body);
  c.fillRect({x + preedit, b.y + (b.h - h) / 2, 2, h}, s.accent);
}
} // namespace dnx::ui
