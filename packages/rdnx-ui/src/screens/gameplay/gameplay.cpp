#include <algorithm>
#include <cmath>

#include <dnx/ui/image.h>
#include <dnx/ui/screens/gameplay.h>

namespace dnx::ui {
namespace {
using render::Color;
constexpr float margin = 36, step = 61, rowGap = 16;
constexpr std::string_view digits = "0123456789";

ModeSummary singleLabel(HudLabel label) {
  ModeSummary row;
  row.options[0] = std::move(label);
  return row;
}

template <std::size_t N>
ModeSummary optionRow(const std::array<HudLabel, N> &labels) {
  ModeSummary row;
  std::copy(labels.begin(), labels.end(), row.options.begin());
  return row;
}

bool hasLabel(const ModeSummary &row) {
  if (!row.status.text.empty()) {
    return true;
  }
  return std::ranges::any_of(
      row.options, [](const HudLabel &label) { return !label.text.empty(); });
}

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
  // Split the feather vertically to approximate the product of the two fades,
  // batched into a single triangles draw call.
  constexpr int bands = 16;
  std::array<render::Vertex, (bands + 1) * 4> vertices{};
  std::array<int, bands * 12> indices{};
  for (int i = 0; i <= bands; ++i) {
    const auto fade = opacity(color, 1 - float(i) / bands);
    const float y = i * 144.f / bands;
    const std::size_t base = static_cast<std::size_t>(i) * 4;
    vertices[base + 0] = {{left, y}, clear, {}};
    vertices[base + 1] = {{left + edge, y}, fade, {}};
    vertices[base + 2] = {{right - edge, y}, fade, {}};
    vertices[base + 3] = {{right, y}, clear, {}};
  }
  for (int i = 0; i < bands; ++i) {
    const int r0 = i * 4, r1 = (i + 1) * 4;
    const std::size_t idx = static_cast<std::size_t>(i) * 12;
    indices[idx + 0] = r0 + 0;
    indices[idx + 1] = r0 + 1;
    indices[idx + 2] = r1 + 1;
    indices[idx + 3] = r0 + 0;
    indices[idx + 4] = r1 + 1;
    indices[idx + 5] = r1 + 0;
    indices[idx + 6] = r0 + 2;
    indices[idx + 7] = r0 + 3;
    indices[idx + 8] = r1 + 3;
    indices[idx + 9] = r0 + 2;
    indices[idx + 10] = r1 + 3;
    indices[idx + 11] = r1 + 2;
  }
  canvas.triangles(vertices, indices);
}
} // namespace

GameplayHud::GameplayHud() { attach(pause_); }

GameplayHud::FooterColumn::FooterColumn(Align align)
    : align_(align), top_{align, Typeface::Title, HudStyle::captionSize},
      bottom_{align, Typeface::Title, HudStyle::captionSize} {
  column_.setGap(rowGap);
  column_.add(top_);
  column_.add(bottom_);
}

void GameplayHud::FooterColumn::setRows(ModeSummary top, ModeSummary bottom) {
  const bool gap = hasLabel(top) && hasLabel(bottom);
  top_.setModes(std::move(top));
  bottom_.setModes(std::move(bottom));
  column_.setGap(gap ? rowGap : 0);
}

void GameplayHud::FooterColumn::measure(const Layout &l, Extent available) {
  size_ = column_.measure(l, available).preferred;
}

void GameplayHud::FooterColumn::arrange(const Layout &l, Rect footer) {
  float x = footer.x;
  if (align_ == Align::End) {
    x = footer.x + footer.w - size_.width;
  } else if (align_ == Align::Center) {
    x = footer.x + (footer.w - size_.width) / 2;
  }
  const float y = footer.y + (footer.h - size_.height) / 2;
  column_.arrange(l, {x, y, size_.width, size_.height});
}

void GameplayHud::FooterColumn::draw(render::Canvas &canvas,
                                     const Style &style) const {
  top_.drawAt(canvas, style, top_.bounds());
  bottom_.drawAt(canvas, style, bottom_.bounds());
}

void GameplayHud::setStyle(HudStyle style) {
  style_ = std::move(style);
  pause_.setStyle(style_);
  invalidate();
}

void GameplayHud::setInfo(HudInfo info) {
  leftColumn_.setRows(singleLabel(info.status), singleLabel(info.difficulty));
  rightColumn_.setRows(optionRow(info.upperModes), optionRow(info.lowerModes));
  info_ = std::move(info);
  reset();
  invalidate();
}

void GameplayHud::reset() {
  pause_.reset();
  hint_.reset();
  debugHud_.reset();
}

void GameplayHud::Counter::set(int next) {
  if (next == value) {
    return;
  }
  value = next;
  text = std::to_string(value);
}

void GameplayHud::update(const HudView &view, float seconds) {
  const float progress = std::clamp(view.progress, 0.f, 1.f);
  const bool hintChanged =
      (!view.hint && hint_) || (view.hint && (!hint_ || *hint_ != *view.hint));
  const bool debugChanged =
      (!view.debugHud && debugHud_) ||
      (view.debugHud && (!debugHud_ || *debugHud_ != *view.debugHud));
  const bool changed = score_.value != view.score ||
                       combo_.value != view.combo || progress_ != progress ||
                       health_ != view.health || hintChanged || debugChanged;
  score_.set(view.score);
  combo_.set(view.combo);
  progress_ = progress;
  health_ = view.health;
  if (!view.hint) {
    hint_.reset();
  } else if (hintChanged) {
    hint_.emplace(*view.hint);
    if (context() && !needsMeasure()) {
      hintLine_ = textLine(context()->style().font(TextSize::Caption), *hint_,
                           captionBaseline_);
    }
  }
  if (!view.debugHud) {
    debugHud_.reset();
  } else if (debugChanged) {
    debugHud_.emplace(*view.debugHud);
  }
  pause_.update(view.mode, seconds);
  if (changed) {
    invalidatePaint();
  }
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

  leftColumn_.measure(l, available);
  rightColumn_.measure(l, available);
  const auto &caption = l.style.font(TextSize::Caption);
  captionBaseline_ =
      l.measureText({{}, caption}, HudStyle::captionSize).baseline;
  const auto captionLine = [&](std::string_view text) {
    return textLine(caption, text, captionBaseline_);
  };
  constexpr float footerGap = 48;
  const float sideWidth = std::max(leftColumn_.width(), rightColumn_.width());
  centerWidth_ =
      std::max(0.f, available.width - 2 * (margin + sideWidth + footerGap));
  const auto &font = l.style.font(TextSize::Title);
  const auto title =
      fitText(l, info_.title, TextSize::Title, std::min(1425.f, centerWidth_),
              font, fittedTitle_);
  title_ = textLine(fittedTitle_.view().valid() ? fittedTitle_.view() : font,
                    info_.title, title.baseline);
  authorFont_ = l.style.font(TextSize::Title).resized(HudStyle::captionSize);
  const auto authorFace = authorFont_.view();
  const auto authorBaseline =
      l.measureText({{}, authorFace}, HudStyle::captionSize).baseline;
  author_ = textLine(authorFace, info_.author, authorBaseline);

  if (hint_) {
    hintLine_ = captionLine(*hint_);
  }

  pause_.measure(l, available);
  return {available, {}};
}

void GameplayHud::onArrange(const Layout &l, Rect area) {
  prepareDigits_ = true;
  pause_.arrange(l, area);
  const Rect footer{margin, info_.bottomLine, area.w - 2 * margin,
                    area.h - info_.bottomLine};
  leftColumn_.arrange(l, footer);
  rightColumn_.arrange(l, footer);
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
  leftColumn_.draw(canvas, s);
  rightColumn_.draw(canvas, s);

  if (centerWidth_ > 0) {
    auto clip = canvas.clip({(area.w - centerWidth_) / 2, info_.bottomLine,
                             centerWidth_, area.h - info_.bottomLine});
    const auto subtitle = hint_ ? hintLine_ : author_;
    const auto [titleY, subtitleY] = textPairY(title_, subtitle, center);
    const auto fitted = fittedTitle_.view();
    const auto &titleFace = fitted.valid() ? fitted : s.font(TextSize::Title);
    const auto inkCenter = [](float origin, const TextLine &line) {
      return origin - line.heightAboveBaseline() / 2 + line.baseline;
    };
    drawLine(canvas, {area.w / 2, inkCenter(titleY, title_)}, info_.title,
             titleFace, s.primary, Align::Center);

    if (hint_) {
      drawLine(canvas, {area.w / 2, inkCenter(subtitleY, hintLine_)}, *hint_,
               font, style_.subtitle, Align::Center);
    } else if (!info_.author.empty()) {
      drawLine(canvas, {area.w / 2, inkCenter(subtitleY, author_)},
               info_.author, authorFont_.view(), s.muted, Align::Center);
    }
  }
  if (debugHud_ && !debugHud_->empty()) {
    const auto face = s.titleFont(TextSize::Caption);
    if (face.valid()) {
      constexpr float padX = 18, barHeight = 38;
      constexpr Color bg{0, 0, 0, .58f};
      const Color fg = s.accent;
      const float boxW =
          canvas.measure({*debugHud_, face, fg}).width + padX * 2;
      const float pauseW = std::max(s.minTouch, 114.f);
      const float pauseH = std::max(s.minTouch, 120.f);
      const float leftEdge = area.w / 2 + pauseW / 2 + 18;
      const Rect pill{leftEdge, 12 + (pauseH - barHeight) / 2, boxW, barHeight};
      canvas.fillRect(pill, bg);
      drawLine(canvas, {pill.x + pill.w / 2, pill.y + pill.h / 2}, *debugHud_,
               face, fg, Align::Center);
    }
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
