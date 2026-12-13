#include <dnx/ui/menu.h>

namespace dnx::ui {
Menu::Menu(Factory factory, std::optional<float> rowHeight)
    : VirtualList(rowHeight, 4, std::move(factory)) {}

void Menu::open(Context &context, Component &anchor, std::size_t count,
                float width, std::optional<std::size_t> selected) {
  if (!count) {
    return;
  }
  selected_ = selected && *selected < count ? selected : std::nullopt;
  reload(count);
  center(selected_.value_or(0));
  context.openPopup(anchor, *this, nullptr, width);
}

void Menu::setSelected(std::optional<std::size_t> row) {
  if (!isOpen() || row == selected_) {
    return;
  }
  const auto old = std::exchange(selected_, row);
  if (old) {
    refresh(*old);
  }
  if (row) {
    refresh(*row);
  }
}

void Menu::choose(std::size_t row) {
  if (!context()) {
    return;
  }
  context()->closePopup();
  if (onChoose) {
    onChoose(row);
  }
}
} // namespace dnx::ui
