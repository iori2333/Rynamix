#include "dnx/ui/collection.h"
#include <cmath>
#include <stdexcept>

namespace dnx::ui {
Grid::Grid(std::size_t columns, float height, float columnGap, float rowGap)
    : columns_(columns), height_(height), columnGap_(columnGap),
      rowGap_(rowGap) {
  if (!columns || !(height > 0) || !(columnGap >= 0) || !(rowGap >= 0))
    throw std::invalid_argument("Invalid grid");
}

SizeHint Grid::onMeasure(const Layout &l, Extent e) {
  const float h = std::max(l.style.minTouch, height_);
  const float w =
      std::max(0.f, (e.width - columnGap_ * (columns_ - 1)) / columns_);
  for (auto child : children())
    child.node->measure(l, {w, h});
  const auto rows = (children().size() + columns_ - 1) / columns_;
  const float height = rows ? rows * h + (rows - 1) * rowGap_ : 0;
  return {{e.width, height}, {0, height}};
}

void Grid::onArrange(const Layout &l, Rect b) {
  const float h = std::max(l.style.minTouch, height_);
  const float w = std::max(0.f, (b.w - columnGap_ * (columns_ - 1)) / columns_);
  for (std::size_t i = 0; i < children().size(); ++i)
    children()[i].node->arrange(l,
                                {b.x + (i % columns_) * (w + columnGap_),
                                 b.y + (i / columns_) * (h + rowGap_), w, h});
}

class VirtualList::Rows final : public Column {
public:
  Rows(std::optional<float> height, float gap, Factory factory)
      : Column(Scroll::Enabled), height(height), gap(gap),
        factory(std::move(factory)) {
    if ((height && !(*height > 0)) || !(gap >= 0) || !this->factory)
      throw std::invalid_argument("Invalid virtual list");
  }
  struct Slot {
    std::unique_ptr<VirtualList::Item> row;
    std::optional<std::size_t> index;
  };
  std::vector<Slot> pool;
  std::size_t count = 0, first = 0, end = 0;
  std::optional<std::size_t> target;
  std::optional<float> height;
  float gap;
  Factory factory;

  float effectiveHeight(const Style &style) const {
    return std::max(height.value_or(style.controlHeight), style.minTouch);
  }
  void reload(std::size_t size) {
    count = size;
    for (auto &s : pool)
      s.index.reset();
    first = end = 0;
    invalidate();
  }
  void center(std::size_t i) {
    target = i;
    invalidatePlacement();
  }
  SizeHint onMeasure(const Layout &, Extent e) override { return {e, {}}; }
  float contentHeight(float rowHeight) const {
    if (!count)
      return 0;
    return count * rowHeight + (count - 1) * gap;
  }

  void reserveRows(std::size_t capacity) {
    while (pool.size() < capacity) {
      auto item = factory();
      if (!item)
        throw std::logic_error("Missing virtual row");
      attach(*item);
      pool.push_back({std::move(item), std::nullopt});
    }
  }

  void onArrange(const Layout &layout, Rect area) override {
    const float rowHeight = effectiveHeight(layout.style);
    const float stride = rowHeight + gap;
    auto &scroll = scrollController();
    scroll.setRange(area.h, contentHeight(rowHeight));
    if (target) {
      const float center = *target * stride + rowHeight / 2;
      scroll.scrollTo(center - area.h / 2);
      target.reset();
    }

    const float offset = scroll.offset();
    first = std::min(count, std::size_t((offset + gap) / stride));
    end = std::min(count, std::size_t(std::ceil((offset + area.h) / stride)));
    end = std::max(first, end);
    const auto capacity = std::size_t(std::ceil(area.h / stride)) + 1;
    reserveRows(std::min(count, capacity));

    // Keep the same instance for each row that stays on screen.
    for (auto &slot : pool) {
      if (slot.index && *slot.index >= first && *slot.index < end)
        continue;
      if (slot.index || slot.row->visibleBounds().h > 0)
        slot.row->recycleRow();
      slot.index.reset();
    }
    for (auto index = first; index < end; ++index) {
      auto &slot = pool[index % pool.size()];
      if (slot.index != index) {
        slot.index = index;
        slot.row->bindRow(index);
      }
      const float y = area.y + index * stride - offset;
      slot.row->measure(layout, {area.w, rowHeight});
      slot.row->arrange(layout, {area.x, y, area.w, rowHeight});
    }
    setVisibleRange(0, pool.size());
  }
};
VirtualList::VirtualList(std::optional<float> height, float gap,
                         Factory factory)
    : rows_(std::make_unique<Rows>(height, gap, std::move(factory))),
      viewport_(*rows_) {
  attach(viewport_);
}

VirtualList::~VirtualList() = default;
void VirtualList::reload(std::size_t count) { rows_->reload(count); }

void VirtualList::center(std::size_t index) { rows_->center(index); }

ScrollController &VirtualList::scroll() { return rows_->scrollController(); }

std::pair<std::size_t, std::size_t> VirtualList::range() const {
  return {rows_->first, rows_->end};
}

VirtualList::Item *VirtualList::visible(std::size_t index) {
  if (index < rows_->first || index >= rows_->end)
    return nullptr;
  return rows_->pool[index % rows_->pool.size()].row.get();
}

void VirtualList::refresh(std::size_t index) {
  if (auto *item = visible(index))
    item->bindRow(index);
}

void VirtualList::setHeightLimit(float limit) {
  heightLimit_ = limit;
  invalidate();
}

SizeHint VirtualList::onMeasure(const Layout &l, Extent e) {
  auto hint = viewport_.measure(l, e);
  const float rowHeight = rows_->effectiveHeight(l.style);
  hint.preferred.height = std::min(e.height, rows_->contentHeight(rowHeight));
  if (heightLimit_)
    hint.preferred.height = std::min(hint.preferred.height, *heightLimit_);
  return hint;
}

void VirtualList::onArrange(const Layout &l, Rect b) {
  viewport_.arrange(l, b);
}
} // namespace dnx::ui
