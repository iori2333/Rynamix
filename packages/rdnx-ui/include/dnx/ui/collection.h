#pragma once

#include <memory>

#include <dnx/ui/layout.h>

namespace dnx::ui {
class Grid final : public Component {
public:
  Grid(std::size_t columns, float height, float columnGap = 12,
       float rowGap = 12);
  void add(Component &child) { attach(child); }

private:
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
  std::size_t columns_;
  float height_, columnGap_, rowGap_;
};

// Fixed-height rows are recycled in a ring. Binding never runs during paint.
class VirtualList : public Component {
public:
  class Item : public Component {
  public:
    virtual void bindRow(std::size_t index) = 0;
    void recycleRow() { recycle(); }
  };

  using Factory = std::function<std::unique_ptr<Item>()>;
  // An unspecified row height follows the active style's control height.
  VirtualList(std::optional<float> rowHeight, float gap, Factory factory);
  ~VirtualList() override;
  void reload(std::size_t count);
  void center(std::size_t index);
  // A non-interactive heading at index zero scrolls with the other rows.
  void setHeaderHeight(float height);
  void setHeightLimit(float limit);
  void refresh(std::size_t index);
  Item *visible(std::size_t index);
  std::pair<std::size_t, std::size_t> range() const;
  ScrollController &scroll();

private:
  class Rows;
  std::unique_ptr<Rows> rows_;
  ScrollView viewport_;
  std::optional<float> heightLimit_;
  SizeHint onMeasure(const Layout &, Extent) override;
  void onArrange(const Layout &, Rect) override;
  bool hasContent() const override { return false; }
};
} // namespace dnx::ui
