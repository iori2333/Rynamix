#include <dnx/ui/mode_summary.h>

namespace dnx::ui {
namespace {
constexpr float separatorGap = 9;
}

void ModeLabels::setModes(ModeSummary modes) {
  if (modes_ == modes) {
    return;
  }
  modes_ = std::move(modes);
  invalidate();
}

SizeHint ModeLabels::onMeasure(const Layout &layout, Extent) {
  font_ = face_ == Typeface::Title ? layout.style.titleFont(TextSize::Caption)
                                   : layout.style.font(TextSize::Caption);
  const auto measure = [&](std::string_view text) {
    return layout.measureText({text, font_}, size_);
  };
  const auto separator = measure("/");
  separatorWidth_ = separator.width;
  const auto line = [&](std::string_view text) {
    return textLine(font_, text, separator.baseline);
  };
  const auto status = line(modes_.status.text);
  statusWidth_ =
      modes_.status.text.empty() ? 0 : measure(modes_.status.text).width;
  optionsWidth_ = 0;
  std::array<TextLine, 4> options{};
  TextLine tallest;
  const auto include = [&](TextLine item) {
    if (item.heightAboveBaseline() > tallest.heightAboveBaseline()) {
      tallest = item;
    }
  };
  const auto slash = line("/");

  for (std::size_t i = 0; i < options.size(); ++i) {
    const auto &text = modes_.options[i].text;
    widths_[i] = text.empty() ? 0 : measure(text).width;
    if (!widths_[i]) {
      continue;
    }
    if (optionsWidth_ > 0) {
      optionsWidth_ += separatorWidth_ + 2 * separatorGap;
      include(slash);
    }
    options[i] = line(text);
    include(options[i]);
    optionsWidth_ += widths_[i];
  }

  // The title face uses fixed line slots. Body text shares a baseline.
  if (face_ == Typeface::Title) {
    const float shift = statusWidth_ && optionsWidth_ ? (size_ + 16) / 2 : 0;
    statusY_ = status.centeredY(-shift);
    separatorY_ = slash.centeredY(shift);
    for (std::size_t i = 0; i < options.size(); ++i) {
      origins_[i] = options[i].centeredY(shift);
    }
  } else {
    const auto pair = textPairY(status, tallest, 0);
    statusY_ = pair[0];
    separatorY_ = pair[1];
    origins_.fill(pair[1]);
  }

  float height = statusWidth_ || optionsWidth_ ? size_ : 0;

  if (statusWidth_ && optionsWidth_) {
    height += size_ + 16;
  }

  return {{std::max(statusWidth_, optionsWidth_), height}, {}};
}

void ModeLabels::drawAt(render::Canvas &canvas, const Style &style,
                        Rect b) const {
  const float center = b.y + b.h / 2;
  const auto left = [&](float width) {
    if (align_ == Align::End) {
      return b.x + b.w - width;
    }
    if (align_ == Align::Center) {
      return b.x + (b.w - width) / 2;
    }
    return b.x;
  };
  const auto &status = modes_.status;

  if (statusWidth_) {
    canvas.text({left(statusWidth_), center + statusY_},
                {status.text, font_, status.color});
  }

  float x = left(optionsWidth_);
  bool first = true;

  for (std::size_t i = 0; i < widths_.size(); ++i) {
    if (!widths_[i]) {
      continue;
    }
    if (!first) {
      canvas.text({x + separatorGap, center + separatorY_},
                  {"/", font_, style.muted});
      x += separatorWidth_ + 2 * separatorGap;
    }
    const auto &item = modes_.options[i];
    canvas.text({x, center + origins_[i]}, {item.text, font_, item.color});
    x += widths_[i];
    first = false;
  }
}
} // namespace dnx::ui
