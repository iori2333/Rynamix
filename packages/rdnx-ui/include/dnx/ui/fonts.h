#pragma once

#include <initializer_list>

#include <dnx/ui/style.h>

namespace dnx::ui {
class Fonts {
public:
  using Data = std::shared_ptr<const std::vector<std::uint8_t>>;
  void setText(Data data);
  void setTitle(Data data);
  Style menu();
  Style selection();
  Style results();
  Style gameplay();
  render::FontView digits() const { return digits_.view(); }

private:
  void addTitleFaces(Style &, std::initializer_list<TextSize>);
  Data text_, title_;
  std::array<render::Font, Style::sizes.size()> menuFonts_, titleFonts_;
  render::Font digits_;
};
} // namespace dnx::ui
