#include "dnx/ui/controls.h"
#include "dnx/ui/image.h"
#include "dnx/ui/typography.h"
#include <algorithm>

namespace dnx::ui {
void Label::setText(std::string_view value) {
  if (text_ == value)
    return;
  text_ = value;
  invalidate();
}

SizeHint Label::onMeasure(const Layout &layout, Extent available) {
  lines_.clear();
  if (text_.empty())
    return {};
  const auto &style = layout.style;
  const float size = style.size(role_);
  const std::string_view text = text_;
  const auto measure = [&](std::string_view part) {
    return layout.measureText({part, style.font(role_), style.primary}, size);
  };
  float width = 0, height = 0;
  std::size_t start = 0;
  while (start <= text.size()) {
    const auto newline = text.find('\n', start);
    const auto end = newline == text.npos ? text.size() : newline;
    auto line = text.substr(start, end - start);
    auto metrics = measure(line);
    if (metrics.width > available.width && !line.empty()) {
      // Prefer spaces, but also allow a break between UTF-8 code points.
      std::size_t fit = 0, word = 0;
      for (std::size_t i = 1; i <= line.size(); ++i) {
        if (i < line.size() &&
            (static_cast<unsigned char>(line[i]) & 0xc0) == 0x80)
          continue;
        if (fit && measure(line.substr(0, i)).width > available.width)
          break;
        fit = i;
        if (i < line.size() && line[i] == ' ')
          word = i;
      }
      line = line.substr(0, word ? word : fit);
      metrics = measure(line);
    }
    // Leading belongs between lines. A single line has no trailing gap.
    const float lineHeight = Style::lineHeight(role_, metrics);
    if (!lines_.empty()) {
      const float leading = std::max(0.f, metrics.lineAdvance - lineHeight);
      lines_.back().height += leading;
      height += leading;
    }
    lines_.push_back({start, line.size(), metrics.width, lineHeight});
    width = std::max(width, metrics.width);
    height += lineHeight;
    start += line.size();
    while (start < end && text[start] == ' ')
      ++start;
    if (start == end) {
      if (newline == text.npos)
        break;
      ++start;
    }
  }
  return {{width, height}, {0, height}};
}
void Label::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto box = bounds();
  float y = box.y;
  for (const auto &line : lines_) {
    const float x =
        box.x + (box.w - line.width) * (align_ == Align::Center ? .5f
                                        : align_ == Align::End  ? 1.f
                                                                : 0.f);
    if (y >= visibleBounds().y + visibleBounds().h)
      break;
    if (y + line.height > visibleBounds().y && line.length)
      canvas.text({x, y},
                  {std::string_view(text_).substr(line.start, line.length),
                   style.font(role_), muted_ ? style.muted : style.primary});
    y += line.height;
  }
}

void ButtonBase::setSelected(bool selected) {
  if (selected_ == selected)
    return;
  selected_ = selected;
  invalidatePaint();
}
void ButtonBase::setIcon(render::TextureView icon) {
  icon_ = icon;
  invalidate();
}
SizeHint ButtonBase::onMeasure(const Layout &layout, Extent available) {
  const auto &style = layout.style;
  const float padding = std::min(style.buttonPadding, available.width / 4);
  const float icon = icon_.valid() ? style.iconSize : 0;
  const auto content = children().front().node->measure(
      layout,
      {std::max(0.f, available.width - 2 * padding - icon), available.height});
  const float size = std::max(style.controlHeight, style.minTouch);
  const float height = std::max(size, content.preferred.height);
  return {
      {std::max(size, content.preferred.width + 2 * padding + icon), height},
      {size, height}};
}
void ButtonBase::onArrange(const Layout &layout, Rect area) {
  const float padding = std::min(layout.style.buttonPadding, area.w / 4);
  // Clip at the button edges so descenders can extend past the line box.
  children().front().node->arrange(
      layout, {area.x + padding, area.y,
               std::max(0.f, area.w - 2 * padding -
                                 (icon_.valid() ? layout.style.iconSize : 0)),
               area.h});
}
void ButtonBase::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const auto visual =
      style.buttonVisual({enabled(), pressed(), selected_, hovered(), false});
  if (visual.background.a > 0)
    canvas.fillRect(b, visual.background);
  if (visual.underline)
    style.drawUnderline(canvas, b);
  const float size = style.iconSize * .5f;
  Image{icon_, visual.icon}.draw(canvas,
                                 {b.x + b.w - style.buttonPadding - size,
                                  b.y + (b.h - size) / 2, size, size});
}

void IconButton::setIcon(render::TextureView icon) {
  icon_ = icon;
  invalidatePaint();
}

void IconButton::setTint(render::Color tint) {
  if (tint_ != tint) {
    tint_ = tint;
    invalidatePaint();
  }
}

SizeHint IconButton::onMeasure(const Layout &layout, Extent) {
  const float size = std::max(layout.style.minTouch, layout.style.iconTarget);
  return {{size, size}, {size, size}};
}

void IconButton::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto b = bounds();
  const auto visual =
      style.buttonVisual({enabled(), pressed(), false, hovered(), true});
  if (!tint_ && visual.background.a > 0)
    canvas.fillRect(b, visual.background);
  const float side = size_ > 0 ? size_ : style.iconSize;
  const Rect box{b.x + (b.w - side) / 2, b.y + (b.h - side) / 2, side, side};
  Image{icon_, tint_.value_or(visual.icon)}.draw(canvas, box,
                                                 Image::Fit::Contain);
}

void ActionButton::setText(std::string_view text) {
  if (text_ == text)
    return;
  text_ = text;
  invalidate();
}

void ActionButton::setIcon(render::TextureView icon) {
  icon_ = icon;
  invalidate();
}

SizeHint ActionButton::onMeasure(const Layout &layout, Extent available) {
  const auto role = kind_ == Kind::Primary ? TextSize::Heading : TextSize::Body;
  const float width = std::min(available.width, size_.width);
  const float height = std::max(layout.style.minTouch, size_.height);
  const float inset = 36 + (icon_.valid() ? 48 : 0);
  const auto face = layout.style.font(role);
  const auto metrics =
      fitText(layout, text_, role, width - inset, face, fitted_);
  const auto font = fitted_.view().valid() ? fitted_.view() : face;
  const auto line = textLine(font, text_, metrics.baseline);
  width_ = metrics.width;
  originY_ = line.centeredY(0);
  return {{width, height}, {width, height}};
}

void ActionButton::onDraw(render::Canvas &canvas, const Style &style) const {
  if (text_.empty())
    return;
  const auto b = bounds();
  const bool primary = kind_ == Kind::Primary;
  auto visual =
      style.buttonVisual({enabled(), pressed(), false, hovered(), false});
  if (primary && enabled()) {
    visual.background = pressed()   ? style.muted
                        : hovered() ? style.primary
                                    : style.accent;
    visual.icon = style.onLight;
  }
  canvas.fillRect(b, visual.background);
  const float center = b.y + b.h / 2;
  const float x = b.x + (b.w - width_ + (icon_.valid() ? 48 : 0)) / 2;
  if (icon_.valid()) {
    const float size = primary ? 30.f : 24.f;
    Image{icon_, visual.icon}.draw(canvas,
                                   {x - 46, center - size / 2, size, size});
  }
  const auto role = primary ? TextSize::Heading : TextSize::Body;
  const auto font = fitted_.view().valid() ? fitted_.view() : style.font(role);
  canvas.text({x, center + originY_}, {text_, font, visual.icon});
}
} // namespace dnx::ui
