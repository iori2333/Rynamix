#include "dnx/ui/screen_host.h"
#include <stdexcept>

namespace dnx::ui {
void Transition::begin(Timing timing) {
  if (!(timing.fadeOut > 0 && timing.fadeIn > 0))
    throw std::invalid_argument("Transition durations must be positive");
  timing_ = timing;
  phase_ = Phase::Out;
  player_.seek();
}
bool Transition::advance(double dt, bool ready) {
  if (phase_ == Phase::Idle || phase_ == Phase::Preparing)
    return false;
  player_.advance(dt);
  if (phase_ == Phase::Out && ready && player_.reached(timing_.fadeOut)) {
    phase_ = Phase::Preparing;
    return true;
  }
  if (phase_ == Phase::In && player_.reached(timing_.fadeIn))
    phase_ = Phase::Idle;
  return false;
}
void Transition::framePrepared() {
  if (phase_ == Phase::Preparing) {
    phase_ = Phase::In;
    player_.seek();
  }
}
float Transition::opacity() const {
  switch (phase_) {
  case Phase::Idle:
    return 1;
  case Phase::Out:
    return 1 - render::smoothStep(player_.elapsed() / timing_.fadeOut);
  case Phase::Preparing:
    return 0;
  case Phase::In:
    return render::smoothStep(player_.elapsed() / timing_.fadeIn);
  }
  std::unreachable();
}

bool ScreenHost::begin(Transition::Timing timing) {
  if (active())
    return false;
  transition_.begin(timing);
  context_.setInputEnabled(false);
  return true;
}
bool ScreenHost::advance(double dt, bool ready) {
  if (!active()) {
    context_.advance(static_cast<float>(dt));
    return false;
  }
  const bool swap = transition_.advance(dt, ready);
  if (swap)
    context_.unmount();
  if (!active())
    context_.setInputEnabled(true);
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
  renderLayer(device, context_.needsRedraw(),
              [&] { context_.draw(device.canvas()); });
  device.composite(foreground_.view(), transition_.opacity());
  if (ready)
    transition_.framePrepared();
}
} // namespace dnx::ui
