#pragma once

#include <memory>

#include <dnx/ui/menu.h>

namespace dnx::ui {
struct Option {
  std::string key, label;
  bool enabled = true;
  bool action = false;
  bool deletable = false;
  bool operator==(const Option &) const = default;
};

class OptionRow : public ButtonBase {
public:
  virtual void update(const Option &option) = 0;
  void setDeletable(bool deletable) { deletable_ = deletable; }
  std::function<void()> onLongPress;

protected:
  explicit OptionRow(Align align = Align::Center)
      : row_(Justify::Start, align) {
    setContent(row_);
  }

  bool longPressable() const override {
    return deletable_ && static_cast<bool>(onLongPress);
  }
  void longPress() override {
    if (onLongPress) {
      onLongPress();
    }
  }

  Row row_;

private:
  bool deletable_ = false;
};

using RowFactory = std::function<std::unique_ptr<OptionRow>()>;

// Keeps button identities stable when only labels or selection change.
class Options {
public:
  explicit Options(Linear &host, RowFactory factory);
  void setOptions(std::span<const Option> options);
  void select(std::string_view key);
  OptionRow *selected() const;
  std::string_view label() const;
  std::function<void(std::string)> onChange;

private:
  Linear &host_;
  RowFactory factory_;
  std::vector<Option> options_;
  std::vector<std::unique_ptr<OptionRow>> buttons_;
  std::string key_;
  std::size_t index_ = 0;
};

class ChoiceGroup final : public Linear {
public:
  ChoiceGroup();
  Options options;
};

class Select final : public Button {
public:
  explicit Select(Align rowAlign = Align::Center);
  explicit Select(RowFactory factory);
  void setOptions(std::span<const Option>);
  void setPopupWidth(float width) { popupWidth_ = width; }
  void setSelectedKey(std::string_view key, std::string_view preview = {});
  std::function<void(std::string)> onChange;
  std::function<void(std::string)> onLongPress;

private:
  float popupWidth_ = 0;
  class Slot;
  void updateSelection();
  void longPressRow(std::size_t index);
  std::string key_;
  std::vector<Option> options_;
  std::optional<std::size_t> selected_;
  Menu menu_;
};
} // namespace dnx::ui
