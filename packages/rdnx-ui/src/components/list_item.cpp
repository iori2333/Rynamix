#include <bit>
#include <cmath>

#include <dnx/ui/card.h>
#include <dnx/ui/image.h>
#include <dnx/ui/list_item.h>

namespace dnx::ui {
ListItem::ListItem(ListItemStyle style, Bind bind)
    : bind_(std::move(bind)), style_(style), title_(style.title) {
  attach(title_);
  attach(subtitle_);
}

void ListItem::bindRow(std::size_t index) {
  index_ = index;
  bind_(*this, index);
}

void ListItem::show(const ListItemData &item, bool selected) {
  selected_ = selected;
  deletable_ = item.deletable;
  suffix_ = item.suffix;
  color_ = item.color;
  cover_ = item.cover;
  setEnabled(item.enabled);
  title_.setText(item.title);
  subtitle_.setText(item.subtitle);
  interactionChanged();
  invalidate();
}

void ListItem::interactionChanged() {
  title_.setActive(hovered() || selected_);
  subtitle_.setActive(hovered() || selected_);
}

bool ListItem::longPressable() const {
  return deletable_ && static_cast<bool>(onLongPress);
}

void ListItem::activate() {
  if (onSelect) {
    onSelect(index_);
  }
}

void ListItem::longPress() {
  if (deletable_ && onLongPress) {
    onLongPress(index_);
  }
}

SizeHint ListItem::onMeasure(const Layout &layout, Extent available) {
  const auto &style = layout.style;
  const auto ink = enabled() ? style.primary : style.muted;
  title_.setColor(color_.value_or(ink));
  subtitle_.setColor(style.muted);
  titleHeight_ = title_.measure(layout, available).preferred.height;
  const auto subtitle = subtitle_.measure(layout, available).preferred;
  const bool paired = style_.reserveSubtitle || !subtitle_.text().empty();
  subtitleHeight_ = paired ? subtitle.height : 0;
  if (!suffix_.empty()) {
    const bool useTitle = style_.suffixFace == Typeface::Title;
    const auto role = style_.suffix;
    suffixFont_ = useTitle ? style.titleFont(role) : style.font(role);
    const auto metrics =
        layout.measureText({suffix_, suffixFont_}, Style::size(role));
    suffixWidth_ = metrics.width;
    suffixHeight_ =
        useTitle ? metrics.lineHeight : Style::lineHeight(role, metrics);
  }
  return {available, {}};
}

void ListItem::onArrange(const Layout &layout, Rect area) {
  const float left = style_.reserveCover ? 162.f : style_.padding;
  const float right = suffix_.empty() ? 24.f : suffixWidth_ + 42;
  const float width = std::max(0.f, area.w - left - right);
  const float gap = subtitleHeight_ > 0 ? 12.f : 0.f;
  const float height = titleHeight_ + gap + subtitleHeight_;
  const float top = area.y + (area.h - height) / 2;
  title_.arrange(layout, {area.x + left, top, width, titleHeight_});
  subtitle_.arrange(layout, {area.x + left, top + titleHeight_ + gap, width,
                             subtitleHeight_});
}

void ListItem::drawCover(render::Canvas &canvas, float opacity) const {
  if (cover_.empty()) {
    return;
  }
  const auto b = bounds();
  const Rect box{b.x + 12, b.y + (b.h - 75) / 2, 132, 75};
  const auto pixels = canvas.viewport().pixelBounds(box);
  const int size = std::bit_ceil(static_cast<unsigned>(std::ceil(pixels.w)));
  const auto texture = context()->images().preview(cover_, size);
  if (!texture.valid() || opacity <= 0) {
    return;
  }
  auto clip = canvas.clip(visibleBounds());
  Image{texture, {1, 1, 1, opacity}}.draw(canvas, box);
}

void ListItem::onDraw(render::Canvas &canvas, const Style &style) const {
  auto b = bounds();
  if (style_.framed) {
    b.w -= style_.trailingInset;
    if (selected_ || hovered()) {
      SelectableCard{style.accent, selected_, hovered()}.draw(canvas, style, b);
    }
  } else {
    const auto visual =
        style.buttonVisual({enabled(), pressed(), selected_, hovered(), false});
    canvas.fillRect(b, visual.background);
    if (selected_) {
      style.drawUnderline(canvas, b);
    }
  }
  if (!suffix_.empty()) {
    const render::TextRun text{suffix_, suffixFont_,
                               color_.value_or(style.accent)};
    canvas.text(
        {b.x + b.w - 24 - suffixWidth_, b.y + (b.h - suffixHeight_) / 2}, text);
  }
}

} // namespace dnx::ui
