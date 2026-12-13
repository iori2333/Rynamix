#include "dnx/ui/choices.h"
#include <algorithm>
#include <stdexcept>

namespace dnx::ui {
namespace {
class TextOptionRow final : public OptionRow {
public:
  explicit TextOptionRow(Align align)
      : OptionRow(Align::Stretch), label_(TextSize::Body, align) {
    row_.add(label_, 1);
  }
  void update(const Option &option) override { label_.setText(option.label); }

private:
  void interactionChanged() override { label_.setActive(hovered()); }
  MarqueeLabel label_;
};
RowFactory textRows(Align align) {
  return [align] { return std::make_unique<TextOptionRow>(align); };
}
} // namespace

ChoiceGroup::ChoiceGroup()
    : Linear(Axis::Horizontal, Justify::Equal, Align::Stretch,
             Scroll::Disabled),
      options(*this, textRows(Align::Center)) {}

Options::Options(Linear &host, RowFactory factory)
    : host_(host), factory_(std::move(factory)) {}

void Options::setOptions(std::span<const Option> options) {
  if (std::ranges::equal(options_, options))
    return;
  options_.assign(options.begin(), options.end());
  while (buttons_.size() > options.size())
    buttons_.pop_back();
  for (std::size_t i = 0; i < options_.size(); ++i) {
    if (i == buttons_.size()) {
      auto row = factory_();
      if (!row)
        throw std::logic_error("Missing option row");
      auto &button = *buttons_.emplace_back(std::move(row));
      button.onClick = [this, i] {
        if (onChange)
          onChange(options_[i].key);
      };
      host_.add(button);
    }
    buttons_[i]->update(options_[i]);
    buttons_[i]->setSelected(false);
  }
  index_ = buttons_.size();
  select(key_);
}
void Options::select(std::string_view key) {
  if (selected() && key == key_)
    return;
  if (auto *old = selected())
    old->setSelected(false);
  if (key != key_)
    key_ = key;
  index_ = std::ranges::find(options_, key_, &Option::key) - options_.begin();
  if (auto *button = selected())
    button->setSelected(true);
}
OptionRow *Options::selected() const {
  return index_ < buttons_.size() ? buttons_[index_].get() : nullptr;
}
std::string_view Options::label() const {
  return selected() ? std::string_view(options_[index_].label)
                    : std::string_view{};
}
Select::Select(Align rowAlign) : Select(textRows(rowAlign)) {}
Select::Select(RowFactory factory)
    : Button(Align::Start), options_(menu_.content(), std::move(factory)) {
  menu_.content().setGap(4);
  onClick = [this] {
    context()->openPopup(*this, menu_, options_.selected(), popupWidth_);
  };
  options_.onChange = [this](std::string key) {
    context()->closePopup();
    if (onChange)
      onChange(std::move(key));
  };
}
void Select::setOptions(std::span<const Option> options) {
  options_.setOptions(options);
  setEnabled(!options.empty());
  setText(options_.label());
}
void Select::setSelectedKey(std::string_view key, std::string_view preview) {
  options_.select(key);
  setText(preview.empty() ? options_.label() : preview);
}
} // namespace dnx::ui
