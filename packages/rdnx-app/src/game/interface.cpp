#include "dnx/interface.h"

namespace dnx {
void Interface::useTheme(Renderer &renderer, const Theme &theme) {
  window_ = renderer.window();
  if (assets_.load(renderer, theme)) {
    titleFonts_ = {};
    menuFonts_ = {};
  }
}
void Interface::shutdown() {
  titleFonts_ = {};
  menuFonts_ = {};
  assets_.clear();
  window_ = nullptr;
}
void Interface::addTitleFaces(ui::Style &style,
                              std::initializer_list<ui::TextSize> roles) {
  for (const auto role : roles) {
    const auto i = static_cast<std::size_t>(role);
    if (!titleFonts_[i].view().valid()) {
      const auto size = style.size(role) * 5 / 6;
      titleFonts_[i] =
          render::Font::load(assets_.title(), size, style.font(role));
    }
    style.titleFonts[i] = titleFonts_[i].view();
  }
}
ui::Style Interface::selectionStyle() {
  auto style = menuStyle();
  addTitleFaces(style,
                {ui::TextSize::Small, ui::TextSize::Body, ui::TextSize::Title});
  return style;
}
ui::Style Interface::resultsStyle() {
  auto style = menuStyle();
  addTitleFaces(style, {ui::TextSize::Caption, ui::TextSize::Body,
                        ui::TextSize::Heading, ui::TextSize::Title,
                        ui::TextSize::Score});
  return style;
}
ui::Style Interface::menuStyle() {
  ui::Style style;
  for (std::size_t i = 0; i < menuFonts_.size(); ++i) {
    if (!menuFonts_[i].view().valid())
      menuFonts_[i] = render::Font::load(assets_.text(), style.sizes[i]);
    style.fonts[i] = menuFonts_[i].view();
  }
  style.minTouch = UiAssets::minimumTouch(window_);
  return style;
}
render::TextureView Interface::menuIcon(ui::Icon icon, int pixels) {
  return assets_.icons().get(icon, pixels).view();
}
} // namespace dnx
