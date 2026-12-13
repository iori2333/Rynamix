#include "dnx/ui/screens/decorations.h"
#include "dnx/ui/card.h"
#include "dnx/ui/decoration_view.h"
#include "dnx/ui/fade.h"
#include "dnx/ui/image.h"
#include "dnx/ui/stat_group.h"
#include "dnx/ui/typography.h"
#include <cmath>
#include <format>

namespace dnx::ui {
namespace {
constexpr std::size_t columns = 6;
constexpr float gap = 9;

class Catalog final : public Column {
public:
  explicit Catalog(ActionQueue<DecorationEvent> &events)
      : Column(Scroll::Enabled), events_(events) {}
  std::vector<DecorationItem> visible;

  void reset(std::vector<DecorationGroup> groups, std::string empty) {
    animate(false);
    scrollController().scrollTo(0);
    empty_ = std::move(empty);
    sections_.clear();
    for (auto &group : groups)
      sections_.emplace_back(std::move(group));
    cells_.clear();
    visible.clear();
    invalidate();
  }
  void setThumbnail(DecorationItem key, render::TextureView image) {
    auto &stored = sections_[key.group].images[key.item - 1];
    if (!stored.valid() && image.valid()) {
      stored = image;
      invalidatePaint();
    }
  }

private:
  struct Group {
    explicit Group(DecorationGroup data)
        : group(std::move(data)), images(group.names.size()) {}
    DecorationGroup group;
    std::vector<render::TextureView> images;
    Fade expansion;
    bool expanded = false;
    float top = 0, height = 0;
    bool expandable() const { return group.names.size() >= columns; }
  };

  class Cell final : public Component {
  public:
    explicit Cell(Catalog &owner) : owner_(owner) { attach(label_); }
    void place(const Layout &l, DecorationItem key, bool header, Rect full,
               Rect visible) {
      if (key != key_ || header != header_)
        recycle();
      key_ = key;
      header_ = header;
      full_ = full;
      const auto &group = owner_.sections_[key.group].group;
      const bool item = !header && key.item != 0;
      label_.setText(item ? std::string_view(group.names[key.item - 1])
                          : std::string_view{});
      selected_ = item && group.selected == key.item;
      label_.setColor(selected_ ? l.style.accent : l.style.muted);
      label_.setActive(selected_ || hovered());
      measure(l, {full.w, full.h});
      arrange(l, visible);
    }

  private:
    SizeHint onMeasure(const Layout &layout, Extent area) override {
      label_.measure(layout, area);
      return {area, {}};
    }
    void onArrange(const Layout &layout, Rect) override {
      label_.arrange(layout,
                     {full_.x + 6, full_.y + full_.h - 33, full_.w - 12, 31});
    }
    void interactionChanged() override {
      label_.setActive(selected_ || hovered());
    }
    bool interactive() const override {
      return !header_ || owner_.sections_[key_.group].expandable();
    }
    void activate() override { owner_.choose(key_, header_); }
    void onDraw(render::Canvas &canvas, const Style &style) const override {
      const auto &section = owner_.sections_[key_.group];
      const auto &group = section.group;
      const auto b = full_;
      const float center = b.y + b.h / 2;
      if (header_) {
        Card{hovered() ? style.hover : style.card}.draw(canvas, b);
        drawLine(canvas, {b.x + 18, center}, group.title,
                 style.font(TextSize::Body), style.primary);
        if (section.expandable())
          Icon::draw(canvas, style,
                     section.expanded ? IconId::ChevronUp : IconId::ChevronDown,
                     {b.x + b.w - 49.5f, center - 13.5f, 27, 27}, style.muted);
        return;
      }
      const bool selected = group.selected == key_.item;
      const auto color = selected ? style.accent : style.muted;
      const float x = b.x + b.w / 2;
      const auto font = style.font(TextSize::Caption);
      if (key_.item == 0) {
        drawLine(canvas, {x, center}, owner_.empty_, font, color,
                 Align::Center);
        return;
      }
      const float side = std::min(b.w - 12, b.h - 39);
      Image{section.images[key_.item - 1]}.draw(
          canvas, {x - side / 2, b.y + 3, side, side}, Image::Fit::Contain);
      if (selected || hovered()) {
        const float left = x - side / 2, top = b.y + 3;
        canvas.fillRect({left, top, side, 3}, color);
        canvas.fillRect({left, top + side - 3, side, 3}, color);
        canvas.fillRect({left, top, 3, side}, color);
        canvas.fillRect({left + side - 3, top, 3, side}, color);
      }
    }
    MarqueeLabel label_{TextSize::Caption, Align::Center};
    bool selected_ = false;
    Catalog &owner_;
    DecorationItem key_{};
    Rect full_{};
    bool header_ = false;
  };

  void choose(DecorationItem key, bool header) {
    auto &section = sections_[key.group];
    if (header) {
      if (section.expanded && scrollController().offset() > section.top)
        scrollController().scrollTo(section.top);
      section.expanded = !section.expanded;
      animate(true);
      invalidatePaint();
    } else if (key.item != section.group.selected) {
      section.group.selected = key.item;
      events_.push({DecorationEvent::Action::Select, key});
      invalidatePlacement();
    }
  }
  void tick(float dt) override {
    bool moving = false;
    for (auto &section : sections_) {
      auto &fade = section.expansion;
      fade.advance(section.expanded, dt, Fade::selection);
      moving |= section.expanded ? !fade.visible() : !fade.hidden();
    }
    animate(moving);
    invalidatePlacement();
  }
  SizeHint onMeasure(const Layout &, Extent available) override {
    return {available, {}};
  }
  Cell &nextCell() {
    if (used_ == cells_.size()) {
      cells_.push_back(std::make_unique<Cell>(*this));
      attach(*cells_.back());
    }
    return *cells_[used_++];
  }

  void onArrange(const Layout &layout, Rect area) override {
    const float header = std::max(54.f, layout.style.minTouch);
    const float tile = std::max(129.f, layout.style.minTouch);
    const float stride = tile + gap;
    const float width = (area.w - (columns - 1) * gap) / columns;
    float height = 0;
    for (auto &section : sections_) {
      section.top = height;
      const auto extraRows = section.group.names.size() / columns;
      section.height = stride * (1 + extraRows * section.expansion.opacity());
      height += header + section.height + layout.style.gap;
    }
    auto &scroll = scrollController();
    scroll.setRange(area.h, height - layout.style.gap);
    const float origin = area.y - scroll.offset();
    const float bottom = area.y + area.h;
    used_ = 0;
    visible.clear();
    for (std::size_t i = 0; i < sections_.size(); ++i) {
      const auto &section = sections_[i];
      const float top = origin + section.top;
      const float end = top + header + section.height;
      if (top >= bottom)
        break;
      if (end + layout.style.gap <= area.y)
        continue;
      float pinned = std::max(area.y, top);
      if (i + 1 < sections_.size())
        pinned = std::min(pinned, origin + sections_[i + 1].top - header);
      const Rect title{area.x, pinned, area.w, header};
      nextCell().place(layout, {i, 0}, true, title, title);

      // Clip both paint and picking below the pinned header and above the
      // animated bottom. Only materialize rows intersecting that interval.
      const float firstY = top + header + gap;
      const float low = pinned + header, high = std::min(end, bottom);
      const auto first = std::size_t(std::max(0.f, (low - firstY) / stride));
      const auto &group = section.group;
      for (auto row = first; row * columns <= group.names.size(); ++row) {
        const float y = firstY + row * stride;
        if (y >= high)
          break;
        const float clipped = std::max(low, y);
        const float h = std::min(high, y + tile) - clipped;
        if (h <= 0)
          continue;
        for (std::size_t col = 0; col < columns; ++col) {
          auto index = row * columns + col;
          if (index > group.names.size())
            break;
          if (section.expansion.hidden() && col + 1 == columns &&
              group.selected >= columns)
            index = group.selected;
          const float x = area.x + col * (width + gap);
          const DecorationItem key{i, index};
          nextCell().place(layout, key, false, {x, y, width, tile},
                           {x, clipped, width, h});
          if (index)
            visible.push_back(key);
        }
      }
    }
    setVisibleRange(0, used_);
  }

  ActionQueue<DecorationEvent> &events_;
  std::string empty_;
  std::vector<Group> sections_;
  std::vector<std::unique_ptr<Cell>> cells_;
  std::size_t used_ = 0;
};

class DecorationBody final : public Component {
public:
  explicit DecorationBody(ActionQueue<DecorationEvent> &events)
      : catalog(events), viewport_(catalog) {
    attach(viewport_);
  }
  Catalog catalog;
  Rect preview;
  DecorationMotion motion;
  DecorationView view;
  DecorationLabels labels;
  void setEffects(std::array<int, 4> effects) {
    if (effects == effects_)
      return;
    effects_ = effects;
    for (std::size_t i = 0; i < effects.size(); ++i) {
      const auto amount = effects[i];
      values_[i] = amount == 0 ? "-" : std::format("{:+d}%", amount);
    }
    invalidatePaint();
  }

private:
  static constexpr Split split{.5f, 36, -12};
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    const auto right =
        split.columns({0, 0, available.width, available.height}).second;
    viewport_.measure(layout, {right.w, right.h});
    return {available, {}};
  }
  void onArrange(const Layout &layout, Rect b) override {
    auto [left, right] = split.columns(b);
    left.h -= 171;
    if (left.x != preview.x || left.y != preview.y || left.w != preview.w ||
        left.h != preview.h) {
      preview = left;
      motion = DecorationMotion(preview);
    }
    viewport_.arrange(layout, right);
  }
  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto p = preview;
    const auto font = style.font(TextSize::Body);
    drawLine(canvas, {p.x + 21, p.y + 30}, labels.preview, font, style.primary);
    const Rect panel{p.x, p.y + p.h + 15, p.w, 156};
    canvas.fillRect(panel, style.previewPanel);
    drawLine(canvas, {panel.x + 21, panel.y + 30}, labels.effects, font,
             style.primary);
    const std::array colors{style.muted, style.gold, style.success,
                            style.warning};
    std::array<Stat, 4> stats;
    for (std::size_t i = 0; i < stats.size(); ++i) {
      const auto amount = effects_[i];
      const bool beneficial = i == 3 ? amount < 0 : amount > 0;
      const auto color = amount == 0  ? style.primary
                         : beneficial ? style.accent
                                      : style.warning;
      stats[i] = {labels.attributes[i], values_[i], colors[i], color};
    }
    StatGroup{TextSize::Body}.draw(
        canvas, style, {panel.x + 21, panel.y + 89.25f}, panel.w - 42, stats);
  }
  std::array<std::string, 4> values_{"-", "-", "-", "-"};
  std::array<int, 4> effects_{};
  ScrollView viewport_;
};
} // namespace
struct DecorationsPage::Impl {
  ActionQueue<DecorationEvent> events;
  DecorationBody body{events};
  IconButton close{IconId::Close};
};

DecorationsPage::DecorationsPage() : data_(std::make_unique<Impl>()) {
  setBody(data_->body);
  setNavigation(data_->close);
  data_->close.onClick = [this] {
    data_->events.push({DecorationEvent::Action::Close});
  };
}
DecorationsPage::~DecorationsPage() = default;
void DecorationsPage::setContent(DecorationLabels labels) {
  data_->events.take();
  data_->body.preview = {};
  data_->body.view = {};
  setTitle(labels.title);
  data_->body.catalog.reset(std::move(labels.groups), std::move(labels.empty));
  data_->body.labels = std::move(labels);
}
void DecorationsPage::setEffects(std::array<int, 4> effects) {
  data_->body.setEffects(effects);
}
std::span<const DecorationItem> DecorationsPage::visibleItems() const {
  return data_->body.catalog.visible;
}
void DecorationsPage::setThumbnail(DecorationItem key,
                                   render::TextureView image) {
  data_->body.catalog.setThumbnail(key, image);
}
Rect DecorationsPage::previewBounds() const { return data_->body.preview; }
DecorationView &DecorationsPage::preview() { return data_->body.view; }
DecorationMotion &DecorationsPage::motion() { return data_->body.motion; }
void DecorationsPage::onDrawUnderlay(render::Canvas &canvas,
                                     float opacity) const {
  const auto area = previewBounds();
  if (opacity <= 0 || area.w <= 0 || area.h <= 0)
    return;
  canvas.fillRect(area, ui::opacity(context()->style().previewPanel, opacity));
  const auto clip = canvas.clip(area);
  data_->body.view.draw(canvas, opacity);
}

std::vector<DecorationEvent> DecorationsPage::takeEvents() {
  return data_->events.take();
}
} // namespace dnx::ui
