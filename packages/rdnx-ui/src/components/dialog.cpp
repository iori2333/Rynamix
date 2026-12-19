#include <algorithm>

#include <dnx/ui/dialog.h>

namespace dnx::ui {
class Dialog::Actions final : public Component {
public:
  Actions() {
    attach(primary_);
    attach(secondary_);
  }

  void setContent(std::string_view primary, std::string_view secondary,
                  bool primaryEnabled, bool single) {
    empty_ = single && primary.empty();
    primary_.setText(primary);
    primary_.setEnabled(!empty_ && primaryEnabled);
    secondary_.setText(secondary);
    secondary_.setEnabled(!single && !secondary.empty());
    single_ = single;
    invalidate();
  }

  Button primary_, secondary_;

private:
  SizeHint onMeasure(const Layout &layout, Extent available) override {
    if (empty_) {
      return {};
    }
    const float gap = layout.style.gap;
    Extent cell = available;
    if (!single_) {
      cell.width = std::max(0.f, (available.width - gap) / 2);
    }
    const auto primary = primary_.measure(layout, cell);
    if (single_) {
      return {{available.width, primary.preferred.height},
              {primary.minimum.width, primary.minimum.height}};
    }
    const auto secondary = secondary_.measure(layout, cell);
    return {{available.width,
             std::max(primary.preferred.height, secondary.preferred.height)},
            {primary.minimum.width + secondary.minimum.width + gap,
             std::max(primary.minimum.height, secondary.minimum.height)}};
  }

  void onArrange(const Layout &layout, Rect area) override {
    if (empty_) {
      primary_.arrange(layout, {});
      secondary_.arrange(layout, {});
      return;
    }
    if (single_) {
      secondary_.arrange(layout, {});
      primary_.arrange(layout, area);
      return;
    }
    const float gap = layout.style.gap;
    const float width = std::max(0.f, (area.w - gap) / 2);
    secondary_.arrange(layout, {area.x, area.y, width, area.h});
    primary_.arrange(layout, {area.x + width + gap, area.y, width, area.h});
  }

  bool hasContent() const override { return false; }
  bool single_ = false;
  bool empty_ = false;
};

Dialog::Dialog() {
  attach(content_);
  content_.add(title_);
  body_.content().add(message_);
  content_.add(body_, 1);
  actions_ = std::make_unique<Actions>();
  actions_->primary_.onClick = [this] { choice_ = Choice::Primary; };
  actions_->secondary_.onClick = [this] { choice_ = Choice::Secondary; };
  content_.add(*actions_);
  setVisibleRange(0, 0);
}

Dialog::~Dialog() = default;

void Dialog::show(std::string_view title, std::string_view message,
                  std::string_view primary, std::string_view secondary,
                  bool primaryEnabled) {
  present(title, message, primary, secondary, primaryEnabled, false);
}

void Dialog::showNotice(std::string_view title, std::string_view message,
                        std::string_view primary) {
  present(title, message, primary, {}, true, true);
}

void Dialog::showStatus(std::string_view title, std::string_view message) {
  present(title, message, {}, {}, false, true);
}

void Dialog::close() {
  if (!open_) {
    return;
  }
  open_ = false;
  choice_.reset();
  setVisibleRange(0, 0);
  invalidate();
}

void Dialog::present(std::string_view title, std::string_view message,
                     std::string_view primary, std::string_view secondary,
                     bool primaryEnabled, bool single) {
  title_.setText(title);
  message_.setText(message);
  actions_->setContent(primary, secondary, primaryEnabled, single);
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
