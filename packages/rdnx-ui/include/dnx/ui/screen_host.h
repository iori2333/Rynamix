#pragma once

#include <span>

#include <dnx/render/animation.h>
#include <dnx/render/device.h>
#include <dnx/ui/component.h>
#include <dnx/ui/fade.h>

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
  void frameDrawn(bool ready);
  bool active() const { return phase_ != Phase::Idle; }

  bool fadingOut() const {
    return phase_ == Phase::Requested || phase_ == Phase::Out;
  }

  float opacity() const;
  void drawReveal(render::Canvas &canvas, render::Color from) const;

private:
  enum class Phase { Idle, Requested, Out, Preparing, Ready, In };
  render::AnimationPlayer player_;
  Timing timing_ = scene;
  Phase phase_ = Phase::Idle;
};

// A retained layer is refreshed only for content changes or a resized output.
class Layer {
public:
  bool fits(render::Device &device) const {
    const auto size = device.outputSize();
    return target_.valid() && target_.w == size.width &&
           target_.h == size.height;
  }

  template <class Paint>
  void paint(render::Device &device, bool redraw, Paint &&paint) {
    if (!fits(device)) {
      target_ = device.createTarget(device.outputSize());
    } else if (!redraw) {
      return;
    }
    render::Device::Target target(device, target_);
    device.canvas().clear({0, 0, 0, 0});
    paint();
  }

  template <class Paint>
  void repaint(render::Device &device, std::span<const Rect> regions,
               Paint &&paint) {
    render::Device::Target target(device, target_);
    auto &canvas = device.canvas();

    for (const auto &region : regions) {
      canvas.clear(region, {0, 0, 0, 0});
    }
    paint();
  }

  void draw(render::Device &device, float opacity) const {
    device.composite(target_.view(), opacity);
  }

private:
  render::Texture target_;
};

// Closing detaches the interactive tree immediately. Only the last rendered
// frame survives until fade-out ends, never an input target or a borrowed row.
class PopupLayer {
public:
  template <class Paint, class Overlay>
  void draw(render::Device &device, float seconds, std::uint64_t id,
            bool redraw, Paint &&paint, Overlay &&overlay) {
    if (id) {
      if (id_ != id) {
        fade_.reset();
      }
      layer_.paint(device, redraw || id_ != id, paint);
      id_ = id;
    } else if (!id_) {
      return;
    } else if (!layer_.fits(device)) {
      reset();
      return;
    }
    const float opacity = fade_.advance(id != 0, seconds, Fade::overlay);
    if (!id && fade_.hidden()) {
      reset();
    } else if (opacity > 0) {
      layer_.draw(device, opacity);
      overlay(opacity);
    }
  }

  void reset() {
    layer_ = {};
    fade_.reset();
    id_ = 0;
  }

private:
  Layer layer_;
  Fade fade_;
  std::uint64_t id_ = 0;
};

// The app chooses the destination at the swap point. A mounted component
// tree and an immediate screen use the same foreground and transition clock.
class ScreenHost {
public:
  ScreenHost() { context_.overlaysEnabled_ = true; }
  Context &context() { return context_; }
  const Transition &transition() const { return transition_; }
  bool active() const { return transition_.active(); }
  bool begin(Transition::Timing timing);
  bool advance(double dt, bool ready = true);
  void reset();

  void invalidate() {
    foreground_ = {};
    popup_ = {};
  }

  void draw(render::Device &device, bool ready = true);

  template <class Paint>
  void drawImmediate(render::Device &device, bool ready, Paint paint) {
    const float opacity = transition_.opacity();
    if (opacity < 1) {
      foreground_.paint(device, true, paint);
      foreground_.draw(device, opacity);
    } else {
      // Opaque immediate screens draw straight to the output. Release the
      // full-size transition target for the duration of gameplay.
      foreground_ = {};
      paint();
    }
    transition_.frameDrawn(ready);
  }

private:
  Context context_;
  Transition transition_;
  Layer foreground_;
  PopupLayer popup_;
  float seconds_ = 0;
};
} // namespace dnx::ui
