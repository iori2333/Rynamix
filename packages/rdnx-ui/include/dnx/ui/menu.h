#pragma once

#include <dnx/ui/collection.h>

namespace dnx::ui {
// Bind data only for visible rows. A row calls choose() after activation.
class Menu final : public VirtualList {
public:
  explicit Menu(Factory factory, std::optional<float> rowHeight = {});
  void open(Context &, Component &anchor, std::size_t count, float width,
            std::optional<std::size_t> selected = {});
  bool selected(std::size_t row) const { return selected_ == row; }
  bool isOpen() const { return context() != nullptr; }
  void setSelected(std::optional<std::size_t> row);
  void choose(std::size_t row);
  std::function<void(std::size_t)> onChoose;

private:
  std::optional<std::size_t> selected_;
};
} // namespace dnx::ui
