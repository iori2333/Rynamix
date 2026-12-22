#include <algorithm>

#include <dnx/ui/screens/gameplay.h>

namespace dnx::ui {
PauseOverlay::PauseOverlay() {
  attach(back_);
  attach(retry_);
  attach(toggle_);
  back_.onClick = [this] { emit(HudAction::Exit); };
  retry_.onClick = [this] { emit(HudAction::Retry); };
  toggle_.onClick = [this] {
    if (resuming_) {
      resuming_ = false;
      return;
    }
    if (toggleAction_ == HudAction::Resume && !fade_.hidden()) {
      resuming_ = true;
      return;
    }
    emit(toggleAction_);
  };
  reset();
}

void PauseOverlay::emit(HudAction action) {
  if (action_ == HudAction::None) {
    action_ = action;
  }
}

void PauseOverlay::setStyle(const HudStyle &style) {
  tint_ = style.icon;
  toggle_.setTint(tint_);
  toggleAction_ = HudAction::None;
  shade_ = style.pauseOverlay;
  reset();
}

void PauseOverlay::reset() {
  action_ = HudAction::None;
  resuming_ = false;
  fade_.reset();
  update(HudMode::ReadOnly, 0);
}

void PauseOverlay::update(HudMode mode, float seconds) {
  if (mode != HudMode::Paused) {
    resuming_ = false;
  }
  const bool paused = mode == HudMode::Paused && !resuming_;
  const bool interactive = mode != HudMode::ReadOnly;
  if (!interactive) {
    action_ = HudAction::None;
  }
  toggle_.setEnabled(interactive);
  back_.setEnabled(paused);
  retry_.setEnabled(paused);
  const auto action = paused ? HudAction::Resume : HudAction::Pause;
  if (action != toggleAction_) {
    toggleAction_ = action;
    toggle_.setIcon(paused ? IconId::Play : IconId::Pause);
  }
  if (!interactive) {
    fade_.reset();
  }
  const auto tint = opacity(tint_, fade_.advance(paused, seconds, Fade::pause));
  back_.setTint(tint);
  retry_.setTint(tint);
  if (resuming_ && fade_.hidden()) {
    resuming_ = false;
    emit(HudAction::Resume);
  }
}

SizeHint PauseOverlay::onMeasure(const Layout &l, Extent available) {
  for (auto *control : {&toggle_, &back_, &retry_}) {
    control->measure(l, available);
  }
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
  if (!fade_.hidden()) {
    canvas.fillRect(bounds(), opacity(shade_, fade_.opacity()));
  }
}

} // namespace dnx::ui
