#include <algorithm>
#include <cmath>

#include <dnx/ui/image.h>
#include <dnx/ui/screens/gameplay.h>

namespace dnx::ui {
namespace {
using render::Color;
constexpr float margin = 36, step = 61;
constexpr std::string_view digits = "0123456789";

void healthBar(render::Canvas &canvas, float width, float fraction,
               Color color) {
  const float half = width * .5f * std::clamp(fraction, 0.f, 1.f);
  if (half <= 0) {
    return;
  }
  const float left = width * .5f - half, right = width - left;
  const float edge = std::min({96.f, left, half});
  const auto clear = opacity(color, 0);
  if (half > edge) {
    canvas.gradient({left + edge, 0, 2 * (half - edge), 144}, color, clear);
  }
  if (edge <= 0) {
    return;
  }
  // Split the feather vertically to approximate the product of the two fades.
  constexpr int bands = 16;
  for (int i = 0; i < bands; ++i) {
    const auto a = opacity(color, 1 - float(i) / bands),
               b = opacity(color, 1 - float(i + 1) / bands);
    const float y = i * 144.f / bands;
    canvas.gradient({left, y, edge, 144.f / bands}, clear, a, b, clear);
    canvas.gradient({right - edge, y, edge, 144.f / bands}, a, clear, clear, b);
  }
}
} // namespace

GameplayHud::GameplayHud() { attach(pause_); }

void GameplayHud::setStyle(HudStyle style) {
  style_ = std::move(style);
  pause_.setStyle(style_);
  invalidate();
}

void GameplayHud::setInfo(HudInfo info) {
  modes_.setModes(std::move(info.modes));
  info_ = std::move(info);
  reset();
  invalidate();
}

void GameplayHud::reset() {
  pause_.reset();
  hint_.reset();
}

void GameplayHud::Counter::set(int next) {
  if (next == value) {
    return;
  }
  value = next;
  text = std::to_string(value);
}

void GameplayHud::update(const HudView &view, float seconds) {
  score_.set(view.score);
  combo_.set(view.combo);
  progress_ = std::clamp(view.progress, 0.f, 1.f);
  health_ = view.health;
  if (!view.hint) {
    hint_.reset();
  } else if (!hint_ || *hint_ != *view.hint) {
    hint_.emplace(*view.hint);
    if (context() && !needsMeasure()) {
      hintLine_ = textLine(context()->style().font(TextSize::Caption), *hint_,
                           captionBaseline_);
    }
  }
  pause_.update(view.mode, seconds);
  invalidatePaint();
}

SizeHint GameplayHud::onMeasure(const Layout &l, Extent available) {
  // Fit the largest visible glyph in a cell, keeping the original 61-unit
  // advance and at least 9 units of air even for wide display faces.
  auto measureDigits = [&](render::FontView face) {
    float scale = 1;
    for (std::size_t i = 0; i < digits.size(); ++i) {
      const auto box = face.inkBounds(digits.substr(i, 1));
      digits_[i] = box;
      if (box.w > 0 && box.h > 0) {
        scale = std::min({scale, (step - 9) / box.w, 62 / box.h});
      }
    }
    return scale;
  };
  fittedDigits_ = {};
  const auto scale = measureDigits(style_.digits);

  if (scale < 1) {
    fittedDigits_ = style_.digits.resized(
        std::max(1.f, std::floor(HudStyle::digitSize * scale)));
    measureDigits(fittedDigits_.view());
  }

  const auto summary = modes_.measure(l, available).preferred;
  const auto &caption = l.style.font(TextSize::Caption);
  captionBaseline_ =
      l.measureText({{}, caption}, HudStyle::captionSize).baseline;
  const auto captionLine = [&](std::string_view text) {
    return textLine(caption, text, captionBaseline_);
  };
  footerWidth_ = std::max(0.f, available.width - 3 * margin - summary.width);
  const auto &font = l.style.font(TextSize::Title);
  const auto title =
      fitText(l, info_.title, TextSize::Title, std::min(1425.f, footerWidth_),
              font, fittedTitle_);
  title_ = textLine(fittedTitle_.view().valid() ? fittedTitle_.view() : font,
                    info_.title, title.baseline);
  difficulty_ = captionLine(info_.difficulty.text);

  if (hint_) {
    hintLine_ = captionLine(*hint_);
  }

  pause_.measure(l, available);
  return {available, {}};
}

void GameplayHud::onArrange(const Layout &l, Rect area) {
  prepareDigits_ = true;
  pause_.arrange(l, area);
}

void GameplayHud::number(render::Canvas &canvas, const Counter &counter,
                         float right, Color tint) const {
  for (auto it = counter.text.rbegin(); it != counter.text.rend(); ++it) {
    const auto digit = static_cast<std::size_t>(*it - '0');
    const auto &box = digits_.at(digit);
    const auto fitted = fittedDigits_.view();
    canvas.text({right - box.x - box.w, 69 - digits_[0].y - digits_[0].h / 2},
                {digits.substr(digit, 1),
                 fitted.valid() ? fitted : style_.digits, tint});
    right -= step;
  }
}

void GameplayHud::onDraw(render::Canvas &canvas, const Style &s) const {
  if (prepareDigits_) {
    const auto fitted = fittedDigits_.view();
    canvas.prepareText({digits, fitted.valid() ? fitted : style_.digits});
    prepareDigits_ = false;
  }

  const auto area = bounds();
  canvas.gradient({0, 0, area.w, 144}, style_.topGradient,
                  opacity(style_.topGradient, 0));

  if (health_) {
    healthBar(canvas, area.w, *health_, style_.healthGradient);
  }

  constexpr float gap = 48, inset = 94 * .73f;
  number(canvas, score_,
         area.w - info_.rightLine + gap + inset +
             step * (score_.text.size() - 1),
         style_.score);
  number(canvas, combo_, info_.rightLine - gap - 94 + inset, style_.combo);
  const auto &font = s.font(TextSize::Caption);
  const float center = (info_.bottomLine + area.h) / 2;
  modes_.drawAt(canvas, s,
                {margin, info_.bottomLine, area.w - 2 * margin,
                 area.h - info_.bottomLine});
  {
    auto clip = canvas.clip(
        {margin, info_.bottomLine, footerWidth_, area.h - info_.bottomLine});
    const auto fitted = fittedTitle_.view();
    const auto [titleY, subtitleY] =
        textPairY(title_, hint_ ? hintLine_ : difficulty_, center);
    canvas.text({margin, titleY},
                {info_.title, fitted.valid() ? fitted : s.font(TextSize::Title),
                 s.primary});
    canvas.text({margin, subtitleY},
                {hint_ ? *hint_ : info_.difficulty.text, font,
                 hint_ ? style_.subtitle : info_.difficulty.color});
  }
  pause_.drawShade(canvas);
  // Paint directly over the field. The strip never takes part in layout.
  const float h = float(style_.body.h), w = float(style_.head.w);
  const float end = area.w * progress_ - w / 2;

  if (end > 0) {
    Image{style_.body}.draw(canvas, {0, 0, end, h});
  }

  Image{style_.head}.draw(canvas, {end, 0, w, h});
}
} // namespace dnx::ui
