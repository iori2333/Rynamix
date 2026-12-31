#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>

#include <dnx/ui/screens/calibration.h>
#include <dnx/ui/typography.h>

namespace dnx::ui {
namespace {
std::string formatOffsetMs(int ms) {
  return ms > 0 ? std::format("+{} ms", ms) : std::format("{} ms", ms);
}

render::Color blendColor(render::Color a, render::Color b, float t) {
  t = std::clamp(t, 0.f, 1.f);
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
          a.a + (b.a - a.a) * t};
}
} // namespace

void CalibrationPage::BeatPad::setLabels(std::string tapPrompt,
                                         std::string strongBeat,
                                         std::string complete,
                                         std::string offBeat) {
  tapPrompt_ = std::move(tapPrompt);
  strongBeat_ = std::move(strongBeat);
  complete_ = std::move(complete);
  offBeat_ = std::move(offBeat);
  invalidatePaint();
}

void CalibrationPage::BeatPad::update(const CalibrationView &view) {
  view_ = view;
  if (!overlayEnabled()) {
    invalidatePaint();
  }
}

SizeHint CalibrationPage::BeatPad::onMeasure(const Layout &, Extent available) {
  return {{available.width, 320.f}, {400.f, 260.f}};
}

void CalibrationPage::BeatPad::onDraw(render::Canvas &canvas,
                                      const Style &style) const {
  if (!overlayEnabled()) {
    renderPad(canvas, style, 1.f);
  }
}

void CalibrationPage::BeatPad::drawOverlay(render::Canvas &canvas,
                                           const Style &style,
                                           float alpha) const {
  renderPad(canvas, style, alpha);
}

void CalibrationPage::BeatPad::renderPad(render::Canvas &canvas,
                                         const Style &style,
                                         float alpha) const {
  const auto b = bounds();
  if (b.w <= 0 || b.h <= 0 || alpha <= 0) {
    return;
  }

  const float flash = std::clamp(view_.tapFlash, 0.f, 1.f);
  const float strongPulse =
      view_.playing && view_.beatIndex == 0
          ? std::exp(-std::clamp(view_.beatProgress, 0.f, 1.f) * 5.5f)
          : 0.f;

  // Main pad card background.
  const auto bg = blendColor(style.card, style.selected,
                             std::max(flash * 0.45f, strongPulse * 0.22f));
  canvas.fillRect(b, opacity(bg, alpha));

  // Crisp subtle border around the pad; brightens on tap or beat 1.
  const auto borderColor =
      view_.feedbackKind == CalibrationFeedbackKind::OffBeat && flash > 0.1f
          ? style.warning
          : blendColor(style.divider, style.accent,
                       std::max(flash * 0.9f, strongPulse * 0.65f));
  const float border = 2.f;
  const auto edge = opacity(borderColor, alpha);
  canvas.fillRect({b.x, b.y, b.w, border}, edge);
  canvas.fillRect({b.x, b.y + b.h - border, b.w, border}, edge);
  canvas.fillRect({b.x, b.y, border, b.h}, edge);
  canvas.fillRect({b.x + b.w - border, b.y, border, b.h}, edge);

  // 4-Beat visual rhythm guide in the upper band of the pad.
  const float padX = std::min(72.f, b.w * 0.08f);
  const float innerW = std::max(1.f, b.w - 2.f * padX);
  const float beatGap = 18.f;
  const float beatW = std::max(1.f, (innerW - 3.f * beatGap) / 4.f);
  const float beatH = std::clamp(b.h * 0.18f, 52.f, 78.f);
  const float beatY = b.y + std::clamp(b.h * 0.11f, 24.f, 48.f);

  constexpr std::array<std::string_view, 4> beatNums{"1", "2", "3", "4"};
  const auto headingFont = style.titleFont(TextSize::Heading);
  const auto bodyFont = style.font(TextSize::Body);
  const auto captionFont = style.font(TextSize::Caption);

  for (int i = 0; i < 4; ++i) {
    const float x = b.x + padX + i * (beatW + beatGap);
    const bool strong = (i == 0);
    const bool active = view_.playing && view_.beatIndex == i;
    const float pulse =
        active ? std::exp(-std::clamp(view_.beatProgress, 0.f, 1.f) * 5.0f)
               : 0.f;
    const Rect cell{x, beatY, beatW, beatH};
    const auto restColor =
        strong ? blendColor(style.track, style.selected, 0.35f) : style.track;
    const auto activeColor = strong ? style.accent : style.selected;
    canvas.fillRect(cell,
                    opacity(blendColor(restColor, activeColor, pulse), alpha));

    if (strong) {
      const auto accentLine =
          opacity(blendColor(style.accent, style.primary, pulse * 0.4f), alpha);
      canvas.fillRect({cell.x, cell.y + cell.h - 4.f, cell.w, 4.f}, accentLine);
    } else if (pulse > 0.05f) {
      canvas.fillRect({cell.x, cell.y + cell.h - 3.f, cell.w, 3.f},
                      opacity(style.accent, alpha * pulse * 0.7f));
    }

    const auto numColor = strong && pulse > 0.45f
                              ? style.onLight
                              : blendColor(strong ? style.accent : style.muted,
                                           style.primary, pulse);
    drawLine(canvas, {cell.x + cell.w / 2.f, cell.y + cell.h / 2.f},
             beatNums[static_cast<std::size_t>(i)], headingFont,
             opacity(numColor, alpha), Align::Center);
  }

  // Continuous bar sweep indicator directly under the 4 beat blocks.
  const float sweepY = beatY + beatH + 14.f;
  const float sweepH = 6.f;
  canvas.fillRect({b.x + padX, sweepY, innerW, sweepH},
                  opacity(style.track, alpha));
  const float sweepProg = std::clamp(view_.barProgress, 0.f, 1.f);
  if (view_.playing) {
    const float fillW = innerW * sweepProg;
    canvas.fillRect({b.x + padX, sweepY, fillW, sweepH},
                    opacity(style.selected, alpha));
    const float markerW = 10.f;
    const float markerX =
        b.x + padX + std::clamp(fillW - markerW * 0.5f, 0.f, innerW - markerW);
    canvas.fillRect({markerX, sweepY - 3.f, markerW, sweepH + 6.f},
                    opacity(style.accent, alpha));
  }
  // Strong-beat anchor tick at the left edge of Beat 1.
  canvas.fillRect({b.x + padX, sweepY - 5.f, 4.f, sweepH + 10.f},
                  opacity(style.accent, alpha));

  // Center readout: large current/recommended offset + live tap feedback.
  const float centerY = b.y + b.h * 0.57f;
  const auto displayFont = style.titleFont(TextSize::Display);
  const auto offsetText = formatOffsetMs(view_.offsetMs);
  const auto valueColor =
      view_.feedbackKind == CalibrationFeedbackKind::Complete ? style.success
      : view_.sampleCount > 0                                 ? style.accent
                                                              : style.primary;
  drawLine(canvas, {b.x + b.w / 2.f, centerY - 22.f}, offsetText, displayFont,
           opacity(valueColor, alpha), Align::Center);

  std::string_view statusText = tapPrompt_;
  render::Color statusColor = style.muted;
  if (view_.feedbackKind == CalibrationFeedbackKind::Complete) {
    statusText = complete_;
    statusColor = style.success;
  } else if (view_.feedbackKind == CalibrationFeedbackKind::OffBeat) {
    statusText = view_.feedbackText.empty() ? std::string_view(offBeat_)
                                            : view_.feedbackText;
    statusColor = style.warning;
  } else if (view_.feedbackKind == CalibrationFeedbackKind::Accepted &&
             !view_.feedbackText.empty()) {
    statusText = view_.feedbackText;
    statusColor = blendColor(style.primary, style.accent, flash);
  }
  drawLine(canvas, {b.x + b.w / 2.f, centerY + 42.f}, statusText, bodyFont,
           opacity(statusColor, alpha), Align::Center);

  // Sample progress pills at the bottom of the pad.
  const int target = std::max(1, view_.targetSamples);
  const int count = std::clamp(view_.sampleCount, 0, target);
  const float pillGap = 10.f;
  const float pillW =
      std::min(44.f, (innerW - (target - 1) * pillGap) / float(target));
  const float pillsTotal = target * pillW + (target - 1) * pillGap;
  const float pillX = b.x + (b.w - pillsTotal) / 2.f;
  const float pillY = b.y + b.h - 54.f;
  const float pillH = 10.f;
  for (int i = 0; i < target; ++i) {
    const bool filled = i < count;
    const auto color =
        filled ? (count >= target ? style.success : style.accent) : style.track;
    canvas.fillRect({pillX + i * (pillW + pillGap), pillY, pillW, pillH},
                    opacity(color, alpha));
  }
  const auto progressText = std::format("{} / {}", count, target);
  drawLine(canvas, {b.x + b.w / 2.f, pillY + 26.f}, progressText, captionFont,
           opacity(style.muted, alpha), Align::Center);
  if (!strongBeat_.empty()) {
    drawLine(canvas, {b.x + padX + beatW / 2.f, beatY - 14.f}, strongBeat_,
             captionFont, opacity(style.accent, alpha * 0.9f), Align::Center);
  }
}

CalibrationPage::CalibrationPage() {
  setNavigation(close_);
  instruction_.setMuted(true);
  minus10_.setText("-10 ms");
  minus1_.setText("-1 ms");
  plus1_.setText("+1 ms");
  plus10_.setText("+10 ms");
  apply_.setSelected(true);

  adjustRow_.setGap(16);
  adjustRow_.add(minus10_);
  adjustRow_.add(minus1_);
  adjustRow_.add(zero_);
  adjustRow_.add(plus1_);
  adjustRow_.add(plus10_);

  body_.setGap(20);
  body_.add(instruction_);
  body_.add(pad_, 1.f);
  body_.add(adjustRow_);
  setBody(body_);

  footerActions_.setGap(16);
  footerActions_.add(cancel_);
  footerActions_.add(apply_);
  footer_.add(retry_);
  footer_.add(footerActions_);
  setFooter(footer_);

  close_.onClick = [this] { actions_.push(CalibrationCommand::Close); };
  cancel_.onClick = [this] { actions_.push(CalibrationCommand::Close); };
  retry_.onClick = [this] { actions_.push(CalibrationCommand::Retry); };
  zero_.onClick = [this] { actions_.push(CalibrationCommand::ResetZero); };
  apply_.onClick = [this] { actions_.push(CalibrationCommand::Apply); };
  minus10_.onClick = [this] { actions_.push(AdjustOffset{-10}); };
  minus1_.onClick = [this] { actions_.push(AdjustOffset{-1}); };
  plus1_.onClick = [this] { actions_.push(AdjustOffset{1}); };
  plus10_.onClick = [this] { actions_.push(AdjustOffset{10}); };
}

void CalibrationPage::setLabels(const CalibrationLabels &labels) {
  setTitle(labels.title);
  instruction_.setText(labels.instruction);
  pad_.setLabels(labels.tapPrompt, labels.strongBeat, labels.complete,
                 labels.offBeat);
  zero_.setText(labels.resetZero);
  retry_.setText(labels.retry);
  cancel_.setText(labels.cancel);
  apply_.setText(labels.apply);
}

void CalibrationPage::update(const CalibrationView &view) { pad_.update(view); }

} // namespace dnx::ui
