#include <algorithm>

#include <dnx/ui/decoration_view.h>
#include <dnx/ui/dialog.h>
#include <dnx/ui/grade_badge.h>
#include <dnx/ui/image.h>
#include <dnx/ui/menu.h>
#include "selection_parts.h"

namespace dnx::ui {
using namespace selection;

namespace {
auto split(const Style &style, Rect area) {
  return Split{.35f, 2 * style.gap}.columns(Page::inset(area, style));
}

class ScoreBreakdown final : public Component {
public:
  explicit ScoreBreakdown(const SelectionDetail &detail) : detail_(detail) {}

private:
  SizeHint onMeasure(const Layout &, Extent available) override {
    return {{available.width, rowHeight * detail_.statistics.size()}, {}};
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto box = bounds();
    const auto font = style.titleFont(TextSize::Body);
    float y = box.y + rowHeight / 2;
    for (const auto &stat : detail_.statistics) {
      drawLine(canvas, {box.x + style.buttonPadding, y}, stat.label, font,
               stat.color);
      drawLine(canvas, {box.x + box.w - style.buttonPadding, y}, stat.value,
               font, stat.color, Align::End);
      y += rowHeight;
    }
  }

  static constexpr float rowHeight = 78;
  const SelectionDetail &detail_;
};

constexpr ListItemStyle menuItemStyle{.title = TextSize::Caption};

class ReplayRow final : public VirtualList::Item {
public:
  ReplayRow(Menu &menu, const SelectionDetail &detail)
      : menu_(menu), detail_(detail) {}

  void bindRow(std::size_t index) override {
    index_ = index;
    if (index == 0) {
      if (!heading_) {
        heading_ = std::make_unique<ListItem>(menuItemStyle, ListItem::Bind{});
        attach(*heading_);
      }
      heading_->show({.title = detail_.replayTitle, .enabled = false}, false);
    }
    setVisibleRange(0, index == 0 ? 1 : 0);
    setEnabled(isRecord() && detail_.available);
    invalidate();
  }

private:
  bool isRecord() const { return index_ > 0 && !detail_.replays.empty(); }
  bool hasContent() const override { return index_ != 0; }
  bool interactive() const override { return isRecord(); }
  void activate() override { menu_.choose(index_ - 1); }

  SizeHint onMeasure(const Layout &layout, Extent available) override {
    if (index_ == 0) {
      return heading_->measure(layout, available);
    }
    const auto &style = layout.style;
    if (!isRecord()) {
      fitText(layout, detail_.replayEmpty, TextSize::Caption,
              available.width - 2 * style.buttonPadding,
              style.font(TextSize::Caption), messageFont_);
      return {available, {}};
    }
    const auto &entry = detail_.replays.at(index_ - 1);
    const auto line = [&](const std::string &text, render::FontView face,
                          TextSize role) {
      const auto metrics = layout.measureText({text, face}, Style::size(role));
      return textLine(face, text, metrics.baseline);
    };
    score_ = line(entry.score, style.titleFont(TextSize::Body), TextSize::Body);
    time_ =
        line(entry.timestamp, style.font(TextSize::Caption), TextSize::Caption);
    return {available, {}};
  }

  void onArrange(const Layout &layout, Rect area) override {
    if (index_ == 0) {
      heading_->arrange(layout, area);
    }
  }

  void onDraw(render::Canvas &canvas, const Style &style) const override {
    const auto box = bounds();
    const float left = box.x + style.buttonPadding;
    const float center = box.y + box.h / 2;
    const auto caption = style.font(TextSize::Caption);

    if (!isRecord()) {
      const auto face =
          messageFont_.view().valid() ? messageFont_.view() : caption;
      drawLine(canvas, {left, center}, detail_.replayEmpty, face, style.muted);
      return;
    }

    const auto &entry = detail_.replays.at(index_ - 1);

    if (hovered() || pressed()) {
      const auto visual =
          style.buttonVisual({enabled(), pressed(), false, hovered(), false});
      canvas.fillRect(box, visual.background);
    }

    constexpr float badgeSize = 66;
    Image{entry.icon}.draw(canvas,
                           {left, center - badgeSize / 2, badgeSize, badgeSize},
                           Image::Fit::Contain);
    const float x = left + badgeSize + style.gap;
    const auto y = textPairY(score_, time_, center, TextSpacing::Compact);
    canvas.text({x, y[0]}, {entry.score, style.titleFont(TextSize::Body),
                            entry.scoreColor});
    canvas.text({x, y[1]}, {entry.timestamp, caption, style.muted});
    drawLine(canvas, {box.x + box.w - style.buttonPadding, center}, entry.judge,
             caption, entry.judgeColor, Align::End);
  }

  Menu &menu_;
  const SelectionDetail &detail_;
  std::size_t index_ = 0;
  std::unique_ptr<ListItem> heading_;
  render::Font messageFont_;
  TextLine score_, time_;
};

class PackageFilter final : public ButtonBase {
public:
  PackageFilter() { setContent(content_); }

  void setText(std::string_view name, std::string_view count) {
    content_.name.setText(name);
    content_.count.setText(count);
  }

private:
  class Content final : public Component {
  public:
    Content() {
      attach(name);
      attach(count);
    }

    MarqueeLabel name{TextSize::Caption, Align::Center};
    MarqueeLabel count{TextSize::Small, Align::End};

  private:
    SizeHint onMeasure(const Layout &layout, Extent available) override {
      count.setColor(layout.style.muted);
      const auto countSize = count.measure(layout, available).preferred;
      countWidth_ = countSize.width;
      const auto nameSize = name.measure(layout, available).preferred;
      const float height = std::max(nameSize.height, countSize.height);
      return {{nameSize.width + gap + countWidth_, height},
              {countWidth_, height}};
    }

    void onArrange(const Layout &layout, Rect area) override {
      const float width = std::min(countWidth_, area.w);
      const float remaining = area.w - width;
      name.arrange(layout,
                   {area.x, area.y, std::max(0.f, remaining - gap), area.h});
      count.arrange(layout, {area.x + remaining, area.y, width, area.h});
    }

    bool hasContent() const override { return false; }

    static constexpr float gap = 15;
    float countWidth_ = 0;
  };

  void interactionChanged() override { content_.name.setActive(hovered()); }

  Content content_;
};

template <class Card> class Tiles final : public Component {
public:
  Tiles(std::size_t columns, float height, float columnGap = 12)
      : grid_(columns, height, columnGap) {
    attach(grid_);
  }

  void update(const std::vector<ListItemData> &items,
              std::optional<std::size_t> selected) {
    while (tiles_.size() > items.size()) {
      tiles_.pop_back();
    }
    for (std::size_t i = 0; i < items.size(); ++i) {
      if (i == tiles_.size()) {
        auto tile = std::make_unique<Card>();
        tile->onClick = [this, i] { onClick(i); };
        grid_.add(*tile);
        tiles_.push_back(std::move(tile));
      }
      tiles_[i]->set(items[i], selected == i);
    }
  }

  std::function<void(std::size_t)> onClick;

private:
  SizeHint onMeasure(const Layout &layout, Extent size) override {
    return grid_.measure(layout, size);
  }

  void onArrange(const Layout &layout, Rect box) override {
    grid_.arrange(layout, box);
  }

  bool hasContent() const override { return false; }
  Grid grid_;
  std::vector<std::unique_ptr<Card>> tiles_;
};
} // namespace

struct SelectionPage::Impl {
  SelectionMode mode;
  ActionQueue<SelectionEvent> events;
  SelectionList list;
  SelectionDetail detail;
  DecorationView decoration;
  double gradeTime = 0;
  Navigation navigation;
  TextField search;
  IconButton sort{IconId::Sort};
  PackageFilter filter;
  VirtualList collection;
  Label empty;
  ScrollView preview;
  Information information;
  Column optionBlock;
  Tiles<DifficultyCard> difficulties{5, 129, 15};
  VirtualList stages;
  Label optionsTitle{TextSize::Caption};
  Tiles<Tile> options{4, 81};
  MarqueeLabel error{TextSize::Caption};
  PlayActions footer;
  ScoreBreakdown breakdown{detail};
  Menu menu;
  Menu replayMenu;
  Dialog dialog;
  std::span<const ListItemData> menuItems;
  SelectionPage *owner = nullptr;
  SelectionAction menuAction = SelectionAction::Sort;
  Extent navSize{};
  float previewHeight = 0;
  float footerHeight = 0;

  explicit Impl(SelectionMode mode)
      : mode(mode), navigation(mode, events),
        collection(111, 12, [this] { return collectionRow(); }),
        stages(60, 6, [this] { return stageRow(); }),
        menu([this] { return menuRow(); }, 78),
        replayMenu(
            [this] { return std::make_unique<ReplayRow>(replayMenu, detail); },
            96) {
    menu.onChoose = [this](std::size_t index) {
      if (menuAction == SelectionAction::Filter && !list.importLabel.empty()) {
        if (index == 0) {
          events.push({SelectionAction::Import});
        } else {
          events.push({SelectionAction::Filter, index - 1});
        }
        return;
      }
      events.push({menuAction, index});
    };
    replayMenu.setHeaderHeight(60);
    replayMenu.onChoose = [this](std::size_t index) {
      events.push({SelectionAction::Replay, index});
    };

    stages.setHeightLimit(342);

    auto &body = preview.content();
    body.setGap(36);
    body.add(information);
    body.add(mode == SelectionMode::Songs
                 ? static_cast<Component &>(difficulties)
                 : static_cast<Component &>(stages));
    optionBlock.setGap(12);
    optionsTitle.setMuted(true);
    optionBlock.add(optionsTitle);
    optionBlock.add(options);
    error.setActive(true);
    optionBlock.add(error);
    body.add(optionBlock);

    search.onChange = [this] { events.push({SelectionAction::Search}); };
    difficulties.onClick = [this](std::size_t i) {
      events.push({SelectionAction::Difficulty, i});
    };
    options.onClick = [this](std::size_t i) {
      events.push({SelectionAction::Option, i});
    };
    footer.play.onClick = [this] { events.push({SelectionAction::Play}); };
  }

  std::unique_ptr<ListItem> collectionRow() {
    auto row = std::make_unique<ListItem>(
        ListItemStyle{.framed = true,
                      .reserveSubtitle = true,
                      .reserveCover = mode == SelectionMode::Ranks,
                      .padding = 24,
                      .trailingInset = 9},
        [this](ListItem &row, std::size_t i) {
          row.show(list.rows[i], i == list.selected);
        });
    row->onSelect = [this](std::size_t i) {
      events.push({SelectionAction::Select, i});
    };
    row->onLongPress = [this](std::size_t i) {
      if (i < list.rows.size() && list.rows[i].deletable) {
        events.push({SelectionAction::RemoveItem, i});
      }
    };
    return row;
  }

  std::unique_ptr<ListItem> stageRow() {
    auto row = std::make_unique<ListItem>(
        ListItemStyle{.suffix = TextSize::Body, .suffixFace = Typeface::Title},
        [this](ListItem &row, std::size_t i) {
          row.show(detail.charts[i], detail.chart == i);
        });
    row->onSelect = [this](std::size_t i) {
      events.push({SelectionAction::Stage, i});
    };
    return row;
  }

  std::unique_ptr<ListItem> menuRow() {
    auto row = std::make_unique<ListItem>(
        menuItemStyle, [this](ListItem &row, std::size_t index) {
          if (menuAction == SelectionAction::Filter &&
              !list.importLabel.empty()) {
            if (index == 0) {
              row.show(ListItemData{.title = list.importLabel,
                                    .suffix = "ZIP",
                                    .color = Style{}.accent},
                       false);
              return;
            }
            row.show(menuItems[index - 1], menu.selected(index));
            return;
          }
          row.show(menuItems[index], menu.selected(index));
        });
    row->onSelect = [this](std::size_t index) { menu.choose(index); };
    row->onLongPress = [this](std::size_t row) {
      if (menuAction != SelectionAction::Filter) {
        return;
      }
      std::size_t index = row;
      if (!list.importLabel.empty()) {
        if (row == 0) {
          return;
        }
        index = row - 1;
      }
      if (index >= list.filters.size() || !list.filters[index].deletable) {
        return;
      }
      if (owner) {
        owner->dismissMenu();
      }
      events.push({SelectionAction::Remove, index});
    };
    return row;
  }

  void open(Context &context, Component &anchor, SelectionAction action,
            std::span<const ListItemData> items, float width,
            std::optional<std::size_t> selected = {}) {
    if (items.empty()) {
      return;
    }
    menuAction = action;
    menuItems = items;
    menu.open(context, anchor, items.size(), width, selected);
  }
};

SelectionPage::SelectionPage(SelectionMode mode)
    : data_(std::make_unique<Impl>(mode)) {
  auto &d = *data_;
  d.owner = this;

  if (mode == SelectionMode::Songs) {
    attach(d.search);
    attach(d.sort);
  }

  attach(d.filter);
  attach(d.collection);
  attach(d.preview);
  attach(d.footer);
  attach(d.empty);
  attach(d.navigation);
  attach(d.dialog);

  d.filter.setIcon(IconId::ChevronDown);
  d.sort.onClick = [this] {
    auto &d = *data_;
    d.open(*context(), d.sort, SelectionAction::Sort, d.list.sorting, 330,
           d.list.sortIndex);
  };
  d.filter.onClick = [this] {
    auto &d = *data_;
    const bool import = !d.list.importLabel.empty();
    const auto count = d.list.filters.size() + (import ? 1u : 0u);
    if (count == 0) {
      return;
    }
    d.menuAction = SelectionAction::Filter;
    d.menuItems = d.list.filters;
    d.menu.open(*context(), d.filter, count, 0,
                d.list.filterIndex + (import ? 1u : 0u));
  };
  d.footer.replay.onClick = [this] {
    auto &d = *data_;
    const auto rows =
        d.detail.replays.empty() ? 2 : d.detail.replays.size() + 1;
    d.replayMenu.open(*context(), d.footer.replay, rows, 510);
  };
  d.footer.score.onClick = [this] {
    auto &d = *data_;
    context()->openPopup(d.footer.score, d.breakdown);
  };
}

void SelectionPage::dismissMenu() {
  if (context()) {
    context()->closePopup();
  }
}

SelectionPage::~SelectionPage() = default;

void SelectionPage::setList(SelectionList list) {
  auto &d = *data_;
  if (context()) {
    context()->closePopup();
  }
  d.list = std::move(list);
  d.empty.setText(d.list.empty);
  d.filter.setText(d.list.filter, d.list.count);
  d.filter.setSelected(d.list.filterIndex != 0);
  d.collection.reload(d.list.rows.size());
  d.collection.center(d.list.selected);
  if (d.list.rows.empty()) {
    d.information.clear();
  }
  invalidate();
}

void SelectionPage::select(std::size_t index, bool center) {
  auto &d = *data_;
  const auto previous = std::exchange(d.list.selected, index);
  if (previous != index) {
    d.collection.refresh(previous);
    d.collection.refresh(index);
  }
  if (center) {
    d.collection.center(index);
  }
}

void SelectionPage::setSubtitle(std::size_t index, std::string subtitle) {
  auto &d = *data_;
  if (d.list.rows.at(index).subtitle != subtitle) {
    d.list.rows[index].subtitle = std::move(subtitle);
    d.collection.refresh(index);
  }
}

std::pair<std::size_t, std::size_t> SelectionPage::visibleRows() const {
  return data_->collection.range();
}

void SelectionPage::setDetail(SelectionDetail detail) {
  auto &d = *data_;

  if (context()) {
    context()->closePopup();
  }

  const bool changed = d.detail.key != detail.key;
  d.detail = std::move(detail);
  const auto &view = d.detail;

  if (changed) {
    d.preview.content().scrollController().scrollTo(0);
  }

  d.information.update(view);
  d.optionsTitle.setText(view.optionsTitle);
  d.error.setText(view.error);

  if (d.mode == SelectionMode::Songs) {
    d.difficulties.update(view.charts, view.chart);
  } else {
    d.stages.reload(view.charts.size());
    if (changed) {
      d.stages.center(view.chart.value_or(0));
    }
  }

  d.options.update(view.options, {});
  d.footer.score.set(
      {view.score, {}, {}, !view.statistics.empty(), view.scoreColor});
  d.footer.play.setText(view.start);
  d.footer.play.setEnabled(view.available);
  invalidate();
}

void SelectionPage::setSearch(std::string_view hint, std::string_view text) {
  data_->search.setHint(hint);
  data_->search.setText(text);
}

TextField &SelectionPage::search() { return data_->search; }

Dialog &SelectionPage::dialog() { return data_->dialog; }

bool SelectionPage::navigationContains(Point point) const {
  const auto box = data_->navigation.bounds();
  return point.x >= box.x && point.x < box.x + box.w && point.y >= box.y &&
         point.y < box.y + box.h;
}

std::vector<SelectionEvent> SelectionPage::takeEvents() {
  return data_->events.take();
}

void SelectionPage::prepare(render::Device &device, float seconds) {
  auto &d = *data_;
  context()->layout(device.canvas());
  if (!d.list.rows.empty() && d.detail.grade) {
    d.gradeTime += seconds;
  }
}

void SelectionPage::invalidateHeading() { data_->information.clear(); }

DecorationView &SelectionPage::decoration() { return data_->decoration; }

void SelectionPage::onDrawOverlay(render::Canvas &canvas, float opacity) const {
  auto &d = *data_;
  // Covers arrive independently of the retained labels and selection cards.
  if (d.mode == SelectionMode::Ranks) {
    const auto [first, last] = d.collection.range();
    for (auto i = first; i < last; ++i) {
      if (auto *row = d.collection.visible(i)) {
        static_cast<ListItem *>(row)->drawCover(canvas, opacity);
      }
    }
  }
  d.decoration.draw(canvas, opacity);
  if (!d.list.rows.empty() && d.detail.grade) {
    d.detail.grade->draw(canvas, d.footer.badge(), d.gradeTime, opacity);
  }
}

float SelectionPage::scrollOffset() const {
  return data_->collection.scroll().offset();
}

SizeHint SelectionPage::onMeasure(const Layout &layout, Extent size) {
  auto &d = *data_;
  const auto [left, right] =
      split(layout.style, {0, 0, size.width, size.height});
  d.navSize = d.navigation.measure(layout, size).preferred;
  const Extent collection{left.w, left.h};
  d.filter.measure(layout, collection);
  if (d.mode == SelectionMode::Songs) {
    d.search.measure(layout, collection);
    d.sort.measure(layout, collection);
  }
  d.collection.measure(layout, collection);
  const Extent preview{right.w, right.h};
  d.empty.measure(layout, preview);
  d.dialog.measure(layout, size);
  d.footerHeight = d.footer.measure(layout, preview).preferred.height;
  d.previewHeight = d.preview.measure(layout, preview).preferred.height;
  return {size, {}};
}

void SelectionPage::onArrange(const Layout &layout, Rect area) {
  auto &d = *data_;
  const auto &style = layout.style;
  auto [left, right] = split(style, area);
  const float gap = style.gap / 2;
  const float control = std::max(60.f, style.minTouch);

  if (d.mode == SelectionMode::Songs) {
    d.search.arrange(layout, {left.x, left.y, left.w - control - gap, control});
    d.sort.arrange(layout,
                   {left.x + left.w - control, left.y, control, control});
    left.y += control + gap;
    left.h -= control + gap;
  }

  d.filter.arrange(layout, {left.x, left.y, left.w, control});
  left.y += control + gap;
  left.h -= control + gap;
  d.collection.arrange(layout, left);

  const float overhang = (d.navSize.height - Style::size(TextSize::Title)) / 2;
  const float navX = right.x + right.w - d.navSize.width + overhang;
  const float navY = right.y - overhang;
  d.navigation.arrange(layout, {navX, navY, d.navSize.width, d.navSize.height});
  d.dialog.arrange(layout, area);

  if (d.list.rows.empty()) {
    d.empty.arrange(layout, right);
    d.preview.arrange(layout, {});
    d.footer.arrange(layout, {});
    return;
  }

  d.empty.arrange(layout, {});
  const float footerY = right.y + right.h - d.footerHeight;
  d.footer.arrange(layout, {right.x, footerY, right.w, d.footerHeight});
  const float top = navY + d.navSize.height + gap;
  const float available = std::max(0.f, footerY - top - gap);
  const float height = std::min(d.previewHeight, available);
  const float y = top + (available - height) / 2;
  d.preview.arrange(layout, {right.x, y, right.w, height});
}
} // namespace dnx::ui
