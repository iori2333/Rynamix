#include "dnx/render/animation.h"
#include "dnx/ui/screens/gameplay.h"
#include <algorithm>
namespace dnx::ui {
PauseOverlay::PauseOverlay() {
  attach(back_);
  attach(retry_);
  attach(toggle_);
  back_.action = HudAction::Exit;
  retry_.action = HudAction::Retry;
  toggle_.size = 69;
  reset();
}
void PauseOverlay::Control::activate() {
  if (output_ == HudAction::None)
    output_ = action;
}
void PauseOverlay::Control::onDraw(render::Canvas &canvas,
                                   const Style &) const {
  if (tint.a <= 0 || !icon.valid())
    return;
  const auto b = bounds();
  const float scale = size / std::max(icon.w, icon.h);
  const float w = icon.w * scale, h = icon.h * scale;
  canvas.image(icon, {0, 0, float(icon.w), float(icon.h)},
               {b.x + (b.w - w) / 2, b.y + (b.h - h) / 2, w, h}, tint);
}
void PauseOverlay::setStyle(const HudStyle &style) {
  pause_ = style.pause;
  play_ = style.play;
  back_.icon = style.back;
  retry_.icon = style.retry;
  toggle_.tint = style.icon;
  shade_ = style.pauseOverlay;
  reset();
}
void PauseOverlay::reset() {
  action_ = HudAction::None;
  fade_ = 0;
  update(HudMode::ReadOnly, 0);
}
void PauseOverlay::update(HudMode mode, float seconds) {
  const bool paused = mode == HudMode::Paused;
  const bool interactive = mode != HudMode::ReadOnly;
  if (!interactive)
    action_ = HudAction::None;
  toggle_.setEnabled(interactive);
  back_.setEnabled(paused);
  retry_.setEnabled(paused);
  toggle_.action = paused ? HudAction::Resume : HudAction::Pause;
  toggle_.icon = paused ? play_ : pause_;
  constexpr float duration = .22f;
  fade_ = interactive
              ? std::clamp(fade_ + (paused ? seconds : -seconds) / duration,
                           0.f, 1.f)
              : 0;
  opacity_ = render::smoothStep(fade_);
  back_.tint = retry_.tint = toggle_.tint;
  back_.tint.a = retry_.tint.a = toggle_.tint.a * opacity_;
}
SizeHint PauseOverlay::onMeasure(const Layout &l, Extent available) {
  for (auto *control : {&toggle_, &back_, &retry_})
    control->measure(l, available);
  return {available, {}};
}
void PauseOverlay::onArrange(const Layout &l, Rect area) {
  const float h = std::max(l.style.minTouch, 120.f),
              w = std::max(l.style.minTouch, 114.f);
  const float side = std::max(l.style.minTouch, 108.f),
              spacing = std::max(138.f, w + 18);
  const float center = area.x + area.w / 2;
  toggle_.arrange(l, {center - w / 2, area.y + 12, w, h});
  back_.arrange(l, {center - spacing - side / 2, area.y + 12, side, h});
  retry_.arrange(l, {center + spacing - side / 2, area.y + 12, side, h});
}
void PauseOverlay::drawShade(render::Canvas &canvas) const {
  if (opacity_ > 0) {
    auto color = shade_;
    color.a *= opacity_;
    canvas.fillRect(bounds(), color);
  }
}

} // namespace dnx::ui
