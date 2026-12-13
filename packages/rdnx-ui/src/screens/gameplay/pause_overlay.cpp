#include "dnx/ui/screens/gameplay.h"
#include <algorithm>
namespace dnx::ui {
PauseOverlay::PauseOverlay() {
  attach(back_);
  attach(retry_);
  attach(toggle_);
  back_.onClick = [this] { emit(HudAction::Exit); };
  retry_.onClick = [this] { emit(HudAction::Retry); };
  toggle_.onClick = [this] { emit(toggleAction_); };
  reset();
}
void PauseOverlay::emit(HudAction action) {
  if (action_ == HudAction::None)
    action_ = action;
}

void PauseOverlay::setStyle(const HudStyle &style) {
  pause_ = style.pause;
  play_ = style.play;
  back_.setIcon(style.back);
  retry_.setIcon(style.retry);
  tint_ = style.icon;
  toggle_.setTint(tint_);
  toggleAction_ = HudAction::None;
  shade_ = style.pauseOverlay;
  reset();
}
void PauseOverlay::reset() {
  action_ = HudAction::None;
  fade_.reset();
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
  const auto action = paused ? HudAction::Resume : HudAction::Pause;
  if (action != toggleAction_) {
    toggleAction_ = action;
    toggle_.setIcon(paused ? play_ : pause_);
  }
  if (!interactive)
    fade_.reset();
  const auto tint = opacity(tint_, fade_.advance(paused, seconds, Fade::pause));
  back_.setTint(tint);
  retry_.setTint(tint);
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
  if (!fade_.hidden())
    canvas.fillRect(bounds(), opacity(shade_, fade_.opacity()));
}

} // namespace dnx::ui
