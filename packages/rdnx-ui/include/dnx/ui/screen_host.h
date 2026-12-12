#pragma once
#include "dnx/render/animation.h"
#include "dnx/render/device.h"
#include "dnx/ui/component.h"

namespace dnx::ui {
class Transition {
public:
  struct Timing {
    double fadeOut, fadeIn;
  };
  static constexpr Timing scene{.35, .45}, menu{.18, .18};
  void begin(Timing timing);
  // True exactly once when the caller may replace the outgoing content.
  bool advance(double dt, bool ready);
  void framePrepared();
  bool active() const { return phase_ != Phase::Idle; }
  bool fadingOut() const { return phase_ == Phase::Out; }
  float opacity() const;

private:
  enum class Phase { Idle, Out, Preparing, In };
  render::AnimationPlayer player_;
  Timing timing_ = scene;
  Phase phase_ = Phase::Idle;
};

// The app chooses the destination at the swap point. A mounted component
// tree and an immediate screen use the same foreground and transition clock.
class ScreenHost {
public:
  Context &context() { return context_; }
  const Transition &transition() const { return transition_; }
  bool active() const { return transition_.active(); }
  bool begin(Transition::Timing timing);
  bool advance(double dt, bool ready = true);
  void reset();
  void invalidate() { foreground_ = {}; }
  void draw(render::Device &device, bool ready = true);
  template <class Paint>
  void drawImmediate(render::Device &device, bool ready, Paint paint) {
    const float opacity = transition_.opacity();
    if (opacity < 1) {
      renderLayer(device, true, paint);
      device.composite(foreground_.view(), opacity);
    } else {
      paint();
    }
    if (ready)
      transition_.framePrepared();
  }

private:
  template <class Paint>
  void renderLayer(render::Device &device, bool redraw, Paint &&paint) {
    const auto size = device.outputSize();
    if (!foreground_.valid() || foreground_.w != size.width ||
        foreground_.h != size.height)
      foreground_ = device.createTarget(size);
    else if (!redraw)
      return;
    render::Device::Target target(device, foreground_);
    device.canvas().clear({0, 0, 0, 0});
    paint();
  }
  Context context_;
  Transition transition_;
  render::Texture foreground_;
};
} // namespace dnx::ui
