#include <dnx/ui/dialog.h>

namespace dnx::ui {
Dialog::Dialog() {
  attach(content_);
  content_.add(title_);
  body_.content().add(message_);
  content_.add(body_, 1);
  actions_.add(secondary_);
  actions_.add(primary_);
  content_.add(actions_);
  primary_.setSelected(true);
  primary_.onClick = [this] { choice_ = Choice::Primary; };
  secondary_.onClick = [this] { choice_ = Choice::Secondary; };
  setVisibleRange(0, 0);
}

void Dialog::show(std::string_view title, std::string_view message,
                  std::string_view primary, std::string_view secondary,
                  bool primaryEnabled) {
  title_.setText(title);
  message_.setText(message);
  primary_.setText(primary);
  primary_.setEnabled(primaryEnabled);
  secondary_.setText(secondary);
  body_.content().scrollController().scrollTo(0);
  choice_.reset();
  open_ = true;
  setVisibleRange(0, 1);
  invalidate();
}

std::optional<Dialog::Choice> Dialog::takeChoice() {
  if (!choice_) {
    return {};
  }
  open_ = false;
  setVisibleRange(0, 0);
  invalidate();
  return std::exchange(choice_, std::nullopt);
}

SizeHint Dialog::onMeasure(const Layout &layout, Extent available) {
  if (open_) {
    const float padding = layout.style.titleGap;
    panel_.w = std::min(1080.f, available.width * .9f);
    const float limit = available.height * .8f;
    const auto hint =
        content_.measure(layout, {panel_.w - 2 * padding, limit - 2 * padding});
    panel_.h = std::min(limit, hint.preferred.height + 2 * padding);
  }
  return {available, {}};
}

void Dialog::onArrange(const Layout &layout, Rect area) {
  if (!open_) {
    return;
  }
  panel_.x = area.x + (area.w - panel_.w) / 2;
  panel_.y = area.y + (area.h - panel_.h) / 2;
  const float padding = layout.style.titleGap;
  content_.arrange(layout, {panel_.x + padding, panel_.y + padding,
                            panel_.w - 2 * padding, panel_.h - 2 * padding});
}

void Dialog::onDraw(render::Canvas &canvas, const Style &style) const {
  canvas.fillRect(bounds(), style.card);
  canvas.fillRect(panel_, style.panel);
  canvas.fillRect({panel_.x, panel_.y, panel_.w, style.underlineHeight},
                  style.accent);
}
} // namespace dnx::ui
