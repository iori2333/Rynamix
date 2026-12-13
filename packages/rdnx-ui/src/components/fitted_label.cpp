#include <dnx/ui/controls.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
void FittedLabel::setText(std::string_view text) {
  if (text_ == text) {
    return;
  }
  text_ = text;
  invalidate();
}

SizeHint FittedLabel::onMeasure(const Layout &layout, Extent area) {
  const auto face = face_ == Typeface::Title ? layout.style.titleFont(role_)
                                             : layout.style.font(role_);
  const auto metrics =
      fitText(layout, text_, role_, area.width, face, fitted_, overflowScale_);
  font_ = fitted_.view().valid() ? fitted_.view() : face;
  const auto ink = font_.valid() ? font_.inkBounds(text_) : Rect{};
  height_ = ink.h;
  originY_ = TextLine{ink.y, metrics.baseline}.centeredY(0);
  const float line = Style::lineHeight(role_, metrics);
  return {{metrics.width, line}, {0, line}};
}

void FittedLabel::onDraw(render::Canvas &canvas, const Style &style) const {
  const auto box = bounds();
  canvas.text({box.x, box.y + box.h / 2 + originY_},
              {text_, font_, style.primary});
}
} // namespace dnx::ui
