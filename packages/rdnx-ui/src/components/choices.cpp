#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <dnx/ui/choices.h>

namespace dnx::ui {
namespace {
class TextOptionRow : public OptionRow {
public:
  explicit TextOptionRow(Align align)
      : OptionRow(Align::Stretch), label_(TextSize::Body, align) {
    row_.add(label_, 1);
  }

  void update(const Option &option) override {
    label_.setText(option.label);
    if (option.action) {
      label_.setColor(Style{}.accent);
    } else {
      label_.clearColor();
    }
  }

private:
  void interactionChanged() override { label_.setActive(hovered()); }
  MarqueeLabel label_;
};

class ChoiceRow final : public TextOptionRow {
public:
  explicit ChoiceRow(const ChoiceGroup &group)
      : TextOptionRow(Align::Center), group_(group) {}

private:
  void onDraw(render::Canvas &canvas, const Style &style) const override {
    TextOptionRow::onDraw(canvas, style);
    const auto b = bounds();
    if (b.x <= group_.bounds().x) {
      return;
    }
    const auto view = canvas.viewport();
    const float scale = view.bounds.h / view.logical.height;
    const float width = std::max(1.f, std::round(scale)) / scale;
    canvas.fillRect({b.x, b.y, width, b.h}, style.divider);
  }

  const ChoiceGroup &group_;
};

RowFactory textRows(Align align) {
  return [align] { return std::make_unique<TextOptionRow>(align); };
}
} // namespace

ChoiceGroup::ChoiceGroup()
    : Linear(Axis::Horizontal, Justify::Equal, Align::Stretch,
             Scroll::Disabled),
      options(*this, [this] { return std::make_unique<ChoiceRow>(*this); }) {
  setGap(0);
}

Options::Options(Linear &host, RowFactory factory)
    : host_(host), factory_(std::move(factory)) {}

void Options::setOptions(std::span<const Option> options) {
  if (std::ranges::equal(options_, options)) {
    return;
  }

  options_.assign(options.begin(), options.end());

  while (buttons_.size() > options.size()) {
    buttons_.pop_back();
  }

  for (std::size_t i = 0; i < options_.size(); ++i) {
    if (i == buttons_.size()) {
      auto row = factory_();
      if (!row) {
        throw std::logic_error("Missing option row");
      }
      auto &button = *buttons_.emplace_back(std::move(row));
      button.onClick = [this, i] {
        if (onChange) {
          onChange(options_[i].key);
        }
      };
      host_.add(button);
    }
    buttons_[i]->update(options_[i]);
    buttons_[i]->setEnabled(options_[i].enabled);
    buttons_[i]->setSelected(false);
  }

  index_ = buttons_.size();
  select(key_);
}

void Options::select(std::string_view key) {
  if (selected() && key == key_) {
    return;
  }
  if (auto *old = selected()) {
    old->setSelected(false);
  }
  if (key != key_) {
    key_ = key;
  }
  index_ = std::ranges::find(options_, key_, &Option::key) - options_.begin();
  if (auto *button = selected()) {
    button->setSelected(true);
  }
}

OptionRow *Options::selected() const {
  return index_ < buttons_.size() ? buttons_[index_].get() : nullptr;
}

std::string_view Options::label() const {
  return selected() ? std::string_view(options_[index_].label)
                    : std::string_view{};
}

class Select::Slot final : public VirtualList::Item {
public:
  Slot(Select &owner, std::unique_ptr<OptionRow> row)
      : owner_(owner), row_(std::move(row)) {
    if (!row_) {
      throw std::logic_error("Missing menu row");
    }
    attach(*row_);
    row_->onClick = [this] { owner_.menu_.choose(index_); };
    row_->onLongPress = [this] { owner_.longPressRow(index_); };
  }

  void bindRow(std::size_t index) override {
    index_ = index;
    const auto &option = owner_.options_.at(index);
    row_->update(option);
    row_->setDeletable(option.deletable);
    row_->setEnabled(option.enabled);
    row_->setSelected(owner_.menu_.selected(index));
  }

private:
  SizeHint onMeasure(const Layout &layout, Extent area) override {
    return row_->measure(layout, area);
  }

  void onArrange(const Layout &layout, Rect area) override {
    row_->arrange(layout, area);
  }

  bool hasContent() const override { return false; }
  Select &owner_;
  std::unique_ptr<OptionRow> row_;
  std::size_t index_ = 0;
};

Select::Select(Align rowAlign) : Select(textRows(rowAlign)) {}
Select::Select(RowFactory factory)
    : Button(Align::Start), menu_([this, factory = std::move(factory)] {
        return std::make_unique<Slot>(*this, factory());
      }) {
  onClick = [this] {
    menu_.open(*context(), *this, options_.size(), popupWidth_, selected_);
  };
  menu_.onChoose = [this](std::size_t index) {
    if (onChange) {
      onChange(options_.at(index).key);
    }
  };
}

void Select::longPressRow(std::size_t index) {
  if (index >= options_.size()) {
    return;
  }
  auto key = options_[index].key;
  if (context()) {
    context()->closePopup();
  }
  if (onLongPress) {
    onLongPress(std::move(key));
  }
}

void Select::setOptions(std::span<const Option> options) {
  setEnabled(!options.empty());
  if (std::ranges::equal(options_, options)) {
    return;
  }
  if (menu_.isOpen()) {
    context()->closePopup();
  }
  options_.assign(options.begin(), options.end());
  updateSelection();
  setText(selected_ ? options_[*selected_].label : std::string_view{});
}

void Select::updateSelection() {
  const auto it = std::ranges::find(options_, key_, &Option::key);
  selected_.reset();
  if (it != options_.end()) {
    selected_ = it - options_.begin();
  }
  if (menu_.isOpen()) {
    menu_.setSelected(selected_);
  }
}

void Select::setSelectedKey(std::string_view key, std::string_view preview) {
  if (key_ != key) {
    key_ = key;
    updateSelection();
  }
  if (preview.empty() && selected_) {
    preview = options_[*selected_].label;
  }
  setText(preview);
}
} // namespace dnx::ui
