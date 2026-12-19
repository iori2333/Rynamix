#include <stdexcept>

#include <dnx/ui/screen_host.h>

namespace dnx::ui {
void Transition::begin(Timing timing) {
  if (!(timing.fadeOut > 0 && timing.fadeIn > 0)) {
    throw std::invalid_argument("Transition durations must be positive");
  }
  timing_ = timing;
  phase_ = Phase::Requested;
  player_.seek();
}

bool Transition::advance(double dt, bool ready) {
  if (phase_ == Phase::Idle || phase_ == Phase::Requested ||
      phase_ == Phase::Preparing) {
    return false;
  }

  // dt spans the previous frame, including the swap and the first paint.
  // Start the incoming clock at this frame boundary, after that work.
  if (phase_ == Phase::Ready) {
    phase_ = Phase::In;
    player_.seek();
    return false;
  }
  player_.advance(dt);
  if (phase_ == Phase::Out && ready && player_.reached(timing_.fadeOut)) {
    phase_ = Phase::Preparing;
    return true;
  }
  if (phase_ == Phase::In && player_.reached(timing_.fadeIn)) {
    phase_ = Phase::Idle;
  }
  return false;
}

void Transition::frameDrawn(bool ready) {
  if (phase_ == Phase::Requested) {
    phase_ = Phase::Out;
  } else if (phase_ == Phase::Preparing && ready) {
    phase_ = Phase::Ready;
  }
}

float Transition::opacity() const {
  switch (phase_) {
  case Phase::Idle:
  case Phase::Requested:
    return 1;
  case Phase::Out:
    return 1 - render::smoothStep(player_.elapsed() / timing_.fadeOut);
  case Phase::Preparing:
  case Phase::Ready:
    return 0;
  case Phase::In:
    return render::smoothStep(player_.elapsed() / timing_.fadeIn);
  }
  std::unreachable();
}

void Transition::drawReveal(render::Canvas &canvas, render::Color from) const {
  const auto size = canvas.viewport().logical;
  from.a *= 1 - opacity();
  if (from.a > 0) {
    canvas.fillRect({0, 0, float(size.width), float(size.height)}, from);
  }
}

bool ScreenHost::begin(Transition::Timing timing) {
  if (active()) {
    return false;
  }
  transition_.begin(timing);
  context_.setInputEnabled(false);
  return true;
}

bool ScreenHost::advance(double dt, bool ready) {
  seconds_ = static_cast<float>(dt);
  if (!active()) {
    context_.advance(static_cast<float>(dt));
    return false;
  }
  const bool swap = transition_.advance(dt, ready);
  if (swap) {
    popup_.reset();
    context_.unmount();
  }
  if (!active()) {
    context_.setInputEnabled(true);
  }
  return swap;
}

void ScreenHost::reset() {
  context_.unmount();
  context_.setInputEnabled(true);
  transition_ = {};
  invalidate();
}

void ScreenHost::draw(render::Device &device, bool ready) {
  context_.layout(device.canvas());
  const float opacity = transition_.opacity();
  auto *root = context_.root();
  if (root) {
    root->onDrawUnderlay(device.canvas(), opacity);
  }
  const bool uploaded = context_.images().upload(device);
  const bool uploadedDirty = uploaded && context_.waitingForImage_;
  const bool fullRedraw = context_.needsFullRedraw();
  const bool foregroundFull =
      !foreground_.fits(device) || uploadedDirty || fullRedraw;
  const auto regions = context_.paintRegions();
  const bool popupRedraw =
      fullRedraw || uploadedDirty || !context_.popupRegions().empty();

  if (foregroundFull) {
    foreground_.paint(device, true,
                      [&] { context_.drawPage(device.canvas()); });
  } else if (!regions.empty()) {
    context_.waitingForImage_ = false;
    foreground_.repaint(device, regions, [&] {
      for (const auto &region : regions) {
        context_.drawPageRegion(device.canvas(), region);
      }
    });
  }
  foreground_.draw(device, opacity);
  context_.drawOverlays(device.canvas(), opacity);
  if (root) {
    root->onDrawOverlay(device.canvas(), opacity);
  }
  popup_.draw(
      device, std::exchange(seconds_, 0.f),
      context_.popup_ ? context_.popup_->id() : 0, popupRedraw,
      [&] { context_.drawPopup(device.canvas()); },
      [&](float overlayOpacity) {
        context_.drawPopupOverlays(device.canvas(), overlayOpacity);
      });
  context_.drawTopLayers(device.canvas(), opacity);
  context_.clearRedraw();
  transition_.frameDrawn(ready);
}
} // namespace dnx::ui
