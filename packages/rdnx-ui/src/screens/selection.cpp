#include "selection_parts.h"
#include <algorithm>

namespace dnx::ui {
using namespace selection;

namespace {
struct Columns {
  Rect collection;
  Rect preview;
};

Columns split(const Style &style, Extent size) {
  const float left = size.width * style.horizontalInset;
  const float top = size.height * style.verticalInset;
  const float gutter = 2 * style.gap;
  const float height = size.height - 2 * top;
  const float available = size.width - 2 * left - gutter;
  const float width = available * .35f;
  return {{left, top, width, height},
          {left + width + gutter, top, available - width, height}};
}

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

  void update(const std::vector<SelectionItem> &items,
              std::optional<std::size_t> selected) {
    while (tiles_.size() > items.size())
      tiles_.pop_back();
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
  SelectionIcons icons;
  Navigation navigation;
  TextField search;
  Button sort;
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
  VirtualList menu;
  std::span<const SelectionItem> menuItems;
  std::optional<std::size_t> menuSelection;
  SelectionAction menuAction{};
  Extent navSize{};
  float previewHeight = 0;
  float footerHeight = 0;

  explicit Impl(SelectionMode mode)
      : mode(mode), navigation(mode, events),
        collection(111, 12, [this] { return collectionRow(); }),
        stages(60, 6, [this] { return stageRow(); }),
        menu(78, 4, [this] { return menuRow(); }) {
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

  std::unique_ptr<Entry> collectionRow() {
    auto row = std::make_unique<Entry>(
        EntryKind::Library, [this](Entry &row, std::size_t i) {
          row.show(list.rows[i], i == list.selected,
                   mode == SelectionMode::Ranks);
        });
    row->onSelect = [this](std::size_t i) {
      events.push({SelectionAction::Select, i});
    };
    return row;
  }

  std::unique_ptr<Entry> stageRow() {
    auto row = std::make_unique<Entry>(
        EntryKind::Stage, [this](Entry &row, std::size_t i) {
          row.show(detail.charts[i], detail.chart == i);
        });
    row->onSelect = [this](std::size_t i) {
      events.push({SelectionAction::Stage, i});
    };
    return row;
  }

  std::unique_ptr<Entry> menuRow() {
    auto row = std::make_unique<Entry>(
        EntryKind::Menu, [this](Entry &row, std::size_t i) {
          row.show(menuItems[i], menuSelection == i);
        });
    row->onSelect = [this](std::size_t i) { events.push({menuAction, i}); };
    return row;
  }

  void open(Context &context, Component &anchor, SelectionAction action,
            std::span<const SelectionItem> items, float width,
            std::optional<std::size_t> selected = {}) {
    if (items.empty())
      return;
    menuAction = action;
    menuItems = items;
    menuSelection = selected;
    menu.reload(items.size());
    menu.center(selected.value_or(0));
    context.openPopup(anchor, menu, nullptr, width);
  }
};

SelectionPage::SelectionPage(SelectionMode mode)
    : data_(std::make_unique<Impl>(mode)) {
  auto &d = *data_;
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

  d.sort.onClick = [this] {
    auto &d = *data_;
    d.open(*context(), d.sort, SelectionAction::Sort, d.list.sorting, 330,
           d.list.sortIndex);
  };
  d.filter.onClick = [this] {
    auto &d = *data_;
    d.open(*context(), d.filter, SelectionAction::Filter, d.list.filters, 0,
           d.list.filterIndex);
  };
  d.footer.replay.onClick = [this] {
    auto &d = *data_;
    d.open(*context(), d.footer.replay, SelectionAction::Replay,
           d.detail.replays, 510);
  };
  d.footer.score.onClick = [this] {
    auto &d = *data_;
    if (d.detail.statistics.empty())
      return;
    d.menuItems = d.detail.statistics;
    d.menuSelection.reset();
    d.menu.reload(d.menuItems.size());
    d.menu.center(0);
    context()->openPopup(d.footer.score, d.menu, nullptr, 450);
  };
}

SelectionPage::~SelectionPage() = default;

void SelectionPage::setIcons(const SelectionIcons &icons) {
  auto &d = *data_;
  d.icons = icons;
  d.navigation.setIcons(icons);
  d.sort.setIcon(icons.sort, true);
  d.filter.setIcon(icons.expand);
  d.footer.replay.setIcon(icons.replay, true);
  d.information.clear();
}

void SelectionPage::setList(SelectionList list) {
  auto &d = *data_;
  if (context())
    context()->closePopup();
  d.list = std::move(list);
  d.empty.setText(d.list.empty);
  d.filter.setText(d.list.filter, d.list.count);
  d.filter.setSelected(d.list.filterIndex != 0);
  d.collection.reload(d.list.rows.size());
  d.collection.center(d.list.selected);
  if (d.list.rows.empty())
    d.information.clear();
  invalidate();
}

void SelectionPage::select(std::size_t index, bool center) {
  auto &d = *data_;
  const auto previous = std::exchange(d.list.selected, index);
  if (previous != index) {
    d.collection.refresh(previous);
    d.collection.refresh(index);
  }
  if (center)
    d.collection.center(index);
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

void SelectionPage::setCover(std::size_t index, render::TextureView cover) {
  auto &d = *data_;
  if (d.list.rows.at(index).icon.valid() || !cover.valid())
    return;
  d.list.rows[index].icon = cover;
  if (auto *row = d.collection.visible(index))
    static_cast<Entry *>(row)->setCover(cover);
}

void SelectionPage::setDetail(SelectionDetail detail) {
  auto &d = *data_;
  if (context())
    context()->closePopup();
  const bool changed = d.detail.key != detail.key;
  d.detail = std::move(detail);
  const auto &view = d.detail;
  if (changed)
    d.preview.content().scrollController().scrollTo(0);
  d.information.update(view);
  d.optionsTitle.setText(view.optionsTitle);
  d.error.setText(view.error);
  if (d.mode == SelectionMode::Songs) {
    d.difficulties.update(view.charts, view.chart);
  } else {
    d.stages.reload(view.charts.size());
    if (changed)
      d.stages.center(view.chart.value_or(0));
  }
  d.options.update(view.options, {});
  d.footer.score.set(
      {view.score, {}, {}, !view.statistics.empty(), view.scoreColor});
  d.footer.play.set({view.start, {}, {}, view.available, {}, d.icons.play});
  invalidate();
}

void SelectionPage::setSearch(std::string_view hint, std::string_view text) {
  data_->search.setHint(hint);
  data_->search.setText(text);
}

TextField &SelectionPage::search() { return data_->search; }

bool SelectionPage::navigationContains(Point point) const {
  const auto box = data_->navigation.bounds();
  return point.x >= box.x && point.x < box.x + box.w && point.y >= box.y &&
         point.y < box.y + box.h;
}

std::vector<SelectionEvent> SelectionPage::takeEvents() {
  auto events = data_->events.take();
  if (!events.empty() && context() && context()->popupOpen())
    context()->closePopup();
  return events;
}

void SelectionPage::prepare(render::Device &device, float seconds) {
  auto &d = *data_;
  context()->layout(device.canvas());
  if (!d.list.rows.empty())
    d.information.prepare(device, seconds);
}

void SelectionPage::invalidateHeading() { data_->information.clear(); }

render::TextureView SelectionPage::headingTexture() const {
  return data_->information.texture();
}

Rect SelectionPage::badge() const { return data_->footer.badge(); }

float SelectionPage::scrollOffset() const {
  return data_->collection.scroll().offset();
}

SizeHint SelectionPage::onMeasure(const Layout &layout, Extent size) {
  auto &d = *data_;
  const auto [left, right] = split(layout.style, size);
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
  d.footerHeight = d.footer.measure(layout, preview).preferred.height;
  d.previewHeight = d.preview.measure(layout, preview).preferred.height;
  return {size, {}};
}

void SelectionPage::onArrange(const Layout &layout, Rect area) {
  auto &d = *data_;
  const auto &style = layout.style;
  auto [left, right] = split(style, {area.w, area.h});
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
