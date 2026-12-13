#include <dnx/ui/fonts.h>
#include <dnx/ui/screens/gameplay.h>

namespace dnx::ui {
void Fonts::setText(Data data) {
  auto body = render::Font::load(data, Style::size(TextSize::Body));
  menuFonts_ = {};
  menuFonts_[static_cast<std::size_t>(TextSize::Body)] = std::move(body);
  text_ = std::move(data);
  titleFonts_ = {};
}

void Fonts::setTitle(Data data) {
  digits_ = render::Font::load(data, HudStyle::digitSize);
  title_ = std::move(data);
  titleFonts_ = {};
}

void Fonts::addTitleFaces(Style &style, std::initializer_list<TextSize> roles) {
  for (const auto role : roles) {
    const auto i = static_cast<std::size_t>(role);
    if (!titleFonts_[i].view().valid()) {
      const auto size = style.size(role) * 5 / 6;
      titleFonts_[i] = render::Font::load(title_, size, style.font(role));
    }
    style.titleFonts[i] = titleFonts_[i].view();
  }
}

Style Fonts::selection() {
  auto style = menu();
  addTitleFaces(style, {TextSize::Small, TextSize::Caption, TextSize::Body,
                        TextSize::Title});
  return style;
}

Style Fonts::results() {
  auto style = menu();
  addTitleFaces(style, {TextSize::Caption, TextSize::Body, TextSize::Heading,
                        TextSize::Title, TextSize::Score});
  return style;
}

Style Fonts::menu() {
  Style style;
  for (std::size_t i = 0; i < menuFonts_.size(); ++i) {
    if (!menuFonts_[i].view().valid()) {
      menuFonts_[i] = render::Font::load(text_, style.sizes[i]);
    }
    style.fonts[i] = menuFonts_[i].view();
  }
  return style;
}

Style Fonts::gameplay() {
  auto style = menu();
  addTitleFaces(style, {TextSize::Caption});
  const auto i = static_cast<std::size_t>(TextSize::Caption);
  style.fonts[i] = style.titleFont(TextSize::Caption);
  return style;
}
} // namespace dnx::ui
