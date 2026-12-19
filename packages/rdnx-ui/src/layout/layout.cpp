#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <dnx/ui/layout.h>

namespace dnx::ui {
Linear::Linear(Axis axis, Justify justify, Align align, Scroll scroll)
    : axis_(axis), justify_(justify), align_(align) {
  if (scroll == Scroll::Enabled) {
    scroll_.emplace(*this);
    setVisibleRange(0, 0);
  }
}

void Linear::setGap(float gap) {
  if (!std::isfinite(gap) || gap < 0) {
    throw std::invalid_argument("Invalid gap");
  }
  if (gap_ != gap) {
    gap_ = gap;
    invalidate();
  }
}

float Linear::distribute(float space, float gap) {
  if (items_.empty()) {
    return 0;
  }

  const float count = static_cast<float>(items_.size());
  float preferred = 0, minimum = 0, weight = 0;

  for (std::size_t i = 0; i < items_.size(); ++i) {
    preferred += items_[i].preferred;
    minimum += items_[i].minimum;
    weight += children()[i].weight;
  }

  // Drop gutters before compressing below the minimum operable size.
  if (count > 1) {
    gap = std::min(gap, std::max(0.f, space - minimum) / (count - 1));
  }

  const float available = std::max(0.f, space - gap * (count - 1));
  const float extra = available - preferred;

  for (std::size_t i = 0; i < items_.size(); ++i) {
    auto &item = items_[i];
    if (justify_ == Justify::Equal) {
      item.length = available / count;
    } else if (available < minimum) {
      item.length = item.minimum * (available / minimum);
    } else if (extra < 0) {
      item.length = std::lerp(item.minimum, item.preferred,
                              (available - minimum) / (preferred - minimum));
    } else {
      item.length = item.preferred +
                    (weight > 0 ? extra * (children()[i].weight / weight) : 0);
    }
  }

  if (justify_ == Justify::Between && weight == 0 && count > 1 && extra > 0) {
    gap += extra / (count - 1);
  }

  return gap;
}

SizeHint Linear::onMeasure(const Layout &layout, Extent available) {
  const bool row = axis_ == Axis::Horizontal;
  const float gap = gap_.value_or(layout.style.gap);

  if (scroll_ && !std::isfinite(row ? available.width : available.height)) {
    throw std::invalid_argument("Scrolling requires a finite viewport");
  }

  items_.resize(children().size());
  float sum = 0, minSum = 0, cross = 0, minCross = 0;

  for (std::size_t i = 0; i < items_.size(); ++i) {
    auto &item = items_[i];
    auto *node = children()[i].node;
    // A row measures each child again at its allocated width. Keep its
    // intrinsic width here so siblings can retain their final line breaks.
    if (!row || node->needsMeasure() || !node->id() || item.id != node->id() ||
        rowConstraint_ != available) {
      const auto [pref, min] = node->measure(layout, available);
      item = {row ? pref.width : pref.height,
              row ? min.width : min.height,
              row ? pref.height : pref.width,
              0,
              sum + gap * i,
              node->id()};
      if (!row) {
        cross = std::max(cross, pref.width);
        minCross = std::max(minCross, min.width);
      }
    }
    item.start = sum + gap * i;
    const float main = item.preferred;
    const float least = item.minimum;
    if (justify_ == Justify::Equal) {
      sum = std::max(sum, main);
      minSum = std::max(minSum, least);
    } else {
      sum += main;
      minSum += least;
    }
  }

  if (justify_ == Justify::Equal) {
    sum *= items_.size();
    minSum *= items_.size();
  }

  if (!items_.empty()) {
    sum += gap * (items_.size() - 1);
  }

  content_ = sum;

  if (scroll_ && !items_.empty()) {
    const float cell = (sum - gap * (items_.size() - 1)) / items_.size();
    for (std::size_t i = 0; i < items_.size(); ++i) {
      auto &item = items_[i];
      if (justify_ == Justify::Equal) {
        item.start = i * (cell + gap);
      }
      item.length = justify_ == Justify::Equal ? cell : item.preferred;
    }
  }

  if (!row) {
    return {{cross, scroll_ ? std::min(sum, available.height) : sum},
            {minCross, scroll_ ? 0 : minSum}};
  }

  rowConstraint_ = available;
  // Wrapping can increase row height after widths have been allocated.
  distribute(scroll_ ? std::max(sum, available.width) : available.width, gap);

  for (std::size_t i = 0; i < items_.size(); ++i) {
    auto &item = items_[i];
    const auto hint =
        children()[i].node->measure(layout, {item.length, available.height});
    item.cross = hint.preferred.height;
    cross = std::max(cross, item.cross);
    minCross = std::max(minCross, hint.minimum.height);
  }

  return {{scroll_ ? std::min(sum, available.width) : sum, cross},
          {scroll_ ? 0 : minSum, minCross}};
}

void Linear::onArrange(const Layout &layout, Rect area) {
  const bool row = axis_ == Axis::Horizontal;
  const float space = row ? area.w : area.h;
  const float breadth = row ? area.h : area.w;

  if (scroll_) {
    scroll_->setRange(space, content_);
    if (scroll_->maximum_ > 0) {
      arrangeOverflow(layout, area, scroll_->offset_);
      return;
    }
    setVisibleRange(0, items_.size());
  }

  const float gap = distribute(space, gap_.value_or(layout.style.gap));
  float cursor = row ? area.x : area.y;

  for (std::size_t i = 0; i < items_.size(); ++i) {
    const auto &item = items_[i];
    const float size =
        align_ == Align::Stretch ? breadth : std::min(breadth, item.cross);
    const float offset = align_ == Align::Center ? (breadth - size) / 2
                         : align_ == Align::End  ? breadth - size
                                                 : 0;
    const auto cell = row ? Rect{cursor, area.y + offset, item.length, size}
                          : Rect{area.x + offset, cursor, size, item.length};
    children()[i].node->arrange(layout, cell);
    cursor += item.length + gap;
  }
}

// The same half-open slice drives placement, painting and hit testing.
void Linear::arrangeOverflow(const Layout &layout, Rect area, float offset) {
  const auto clip = visibleBounds();
  const bool row = axis_ == Axis::Horizontal;
  const float origin = (row ? area.x : area.y) - offset;
  const float top = (row ? clip.x : clip.y) - origin,
              bottom = top + (row ? clip.w : clip.h);

  const auto first = std::partition_point(
      items_.begin(), items_.end(),
      [top](const Item &item) { return item.start + item.length <= top; });
  auto end = first;

  while (end != items_.end() && end->start < bottom && clip.h > 0 &&
         clip.w > 0) {
    const float breadth = row ? area.h : area.w;
    const float size =
        align_ == Align::Stretch ? breadth : std::min(breadth, end->cross);
    const float shift = align_ == Align::Center ? (breadth - size) / 2
                        : align_ == Align::End  ? breadth - size
                                                : 0;
    const float pos = origin + end->start;
    children()[end - items_.begin()].node->arrange(
        layout, row ? Rect{pos, area.y + shift, end->length, size}
                    : Rect{area.x + shift, pos, size, end->length});
    ++end;
  }

  setVisibleRange(first - items_.begin(), end - items_.begin());
}

bool Linear::scrolls(Axis axis) const {
  return scroll_ && scroll_->maximum() > 0 && axis == axis_;
}

bool Linear::scrollBy(float delta) {
  return scroll_ && scroll_->scrollTo(scroll_->offset() + delta);
}

void Linear::reveal(const Component &child) {
  if (!scroll_ || !scroll_->maximum()) {
    return;
  }
  for (std::size_t i = 0; i < items_.size(); ++i) {
    if (children()[i].node != &child) {
      continue;
    }
    const auto &item = items_[i];
    const float low = item.start + item.length - scroll_->extent();
    scroll_->scrollTo(
        std::clamp(scroll_->offset(), std::min(low, item.start), item.start));
    return;
  }
}

std::pair<Rect, Rect> Split::columns(Rect area) const {
  const float space = std::clamp(gap, 0.f, std::max(0.f, area.w));
  const float available = std::max(0.f, area.w - space);
  const float left = std::clamp(available * fraction + offset, 0.f, available);
  return {{area.x, area.y, left, area.h},
          {area.x + left + space, area.y, available - left, area.h}};
}

Rect Page::inset(Rect area, const Style &style) {
  const float x = area.w * style.horizontalInset,
              y = area.h * style.verticalInset;
  return {area.x + x, area.y + y, area.w - 2 * x, area.h - 2 * y};
}

Page::Page() {
  attach(title_);
  attach(body_);
  attach(footer_);
  attach(navigation_);
}

void Page::setNavigation(Component &node) { navigation_.add(node); }

void Page::setBody(Component &body) {
  if (!body_.empty()) {
    throw std::logic_error("Page body already set");
  }
  body_.add(body, 1);
}

void Page::setFooter(Component &footer) {
  if (!footer_.empty()) {
    throw std::logic_error("Page footer already set");
  }
  footer_.add(footer, 1);
}

void Page::setOverlay(Component &overlay) {
  if (overlay_) {
    throw std::logic_error("Page overlay already set");
  }
  attach(overlay);
  overlay_ = &overlay;
}

SizeHint Page::onMeasure(const Layout &layout, Extent available) {
  const auto &style = layout.style;
  const auto box = inset({0, 0, available.width, available.height}, style);
  const Extent inner{box.w, box.h};

  auto nav = navigation_.measure(layout, inner).preferred;
  navigationWidth_ = nav.width;
  navigationHeight_ = nav.height;

  const auto title =
      title_.measure(layout, {std::max(0.f, box.w - nav.width), inner.height});
  const auto footer = footer_.measure(layout, inner);
  footerHeight_ = std::min(box.h, footer.preferred.height);

  const float remaining = box.h - footerHeight_;
  // Keep the design title slot independent of the font's line spacing.
  titleTextHeight_ = title.preferred.height;
  const float titleSlot =
      title_.lineCount() > 1 ? titleTextHeight_ : Style::size(TextSize::Title);
  const float navigationBottom = (navigationHeight_ + style.iconSize) / 2;
  titleHeight_ = std::min(
      remaining, std::max(titleSlot, navigationBottom - style.titleGap));

  const float gaps =
      style.titleGap + style.gap + (footer_.empty() ? 0 : style.gap);
  const auto body = body_.measure(
      layout, {box.w, std::max(0.f, remaining - titleHeight_ - gaps)});
  if (overlay_) {
    overlay_->measure(layout, available);
  }

  return {available,
          {std::max(
               {title.minimum.width, body.minimum.width, footer.minimum.width}),
           title.minimum.height + body.minimum.height + footer.minimum.height}};
}

void Page::onArrange(const Layout &layout, Rect area) {
  const auto &style = layout.style;
  const auto box = inset(area, style);
  const float bottom = box.y + box.h - footerHeight_;
  title_.arrange(layout,
                 {box.x, box.y + (titleHeight_ - titleTextHeight_) / 2,
                  std::max(0.f, box.w - navigationWidth_), titleTextHeight_});
  const float extra = (navigationHeight_ - style.iconSize) / 2;
  navigation_.arrange(layout,
                      {box.x + box.w - navigationWidth_ + extra, box.y - extra,
                       navigationWidth_, navigationHeight_});
  const float line = box.y + titleHeight_ + style.titleGap;
  const auto viewport = layout.viewport;
  const float thickness =
      std::max(1.f, viewport.logical.height / viewport.bounds.h);
  divider_ = line + thickness <= bottom
                 ? layout.snap({box.x, line, box.w, thickness})
                 : Rect{};
  const float top = std::min(line + style.gap, bottom);
  const float gap = footer_.empty() ? 0 : style.gap;
  body_.arrange(layout, {box.x, top, box.w, std::max(0.f, bottom - top - gap)});
  footer_.arrange(layout, {box.x, bottom, box.w, footerHeight_});
  if (overlay_) {
    overlay_->arrange(layout, area);
  }
}

void Page::onDraw(render::Canvas &canvas, const Style &style) const {
  if (divider_.h > 0) {
    canvas.fillRect(divider_, style.divider);
  }
}
} // namespace dnx::ui
