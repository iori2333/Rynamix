#pragma once
#include "dnx/animation.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace dnx {
class SceneTransition {
public:
  enum class Mode { Scene, Menu };
  static constexpr double outDuration = .35, inDuration = .45;
  static constexpr double menuFadeDuration = .18;
  void begin(float sourceShade, float targetShade, Mode mode = Mode::Scene) {
    player_.seek();
    phase_ = Phase::Out;
    prepared_ = false;
    mode_ = mode;
    sourceShade_ = sourceShade;
    targetShade_ = targetShade;
  }
  void reset() { phase_ = Phase::Idle; }
  bool active() const { return phase_ != Phase::Idle; }
  bool fadingOut() const { return phase_ == Phase::Out; }
  bool fadingIn() const { return phase_ == Phase::In; }
  bool keepsBackground() const { return active() && mode_ == Mode::Menu; }
  float backgroundBlend() const {
    return keepsBackground() || fadingOut() ? 1.f : opacity();
  }
  void framePrepared() {
    if (phase_ == Phase::Preparing) {
      prepared_ = true;
    }
  }
  bool update(double dt, bool commitReady = true) {
    if (phase_ == Phase::Idle) {
      return false;
    }
    if (phase_ == Phase::Preparing) {
      if (prepared_) {
        phase_ = Phase::In;
        player_.seek();
      }
      return false;
    }
    player_.advance(dt);
    if (phase_ == Phase::Out && player_.reached(fadeOutDuration()) &&
        (commitReady || keepsBackground())) {
      phase_ = Phase::Preparing;
      player_.seek();
      return true;
    }
    if (phase_ == Phase::In && player_.reached(fadeInDuration())) {
      phase_ = Phase::Idle;
    }
    return false;
  }
  float opacity() const {
    switch (phase_) {
    case Phase::Idle:
      return 1;
    case Phase::Out:
      return 1 - smoothStep(player_.elapsed() / fadeOutDuration());
    case Phase::Preparing:
      return 0;
    case Phase::In:
      return smoothStep(player_.elapsed() / fadeInDuration());
    }
    std::unreachable();
  }
  float shade(float current) const {
    if (phase_ == Phase::Idle) {
      return current;
    }
    return phase_ == Phase::Out
               ? std::lerp(sourceShade_, targetShade_,
                           smoothStep(player_.elapsed() / fadeOutDuration()))
               : targetShade_;
  }

private:
  enum class Phase { Idle, Out, Preparing, In };
  double fadeOutDuration() const {
    return mode_ == Mode::Menu ? menuFadeDuration : outDuration;
  }
  double fadeInDuration() const {
    return mode_ == Mode::Menu ? menuFadeDuration : inDuration;
  }
  AnimationPlayer player_;
  Phase phase_ = Phase::Idle;
  Mode mode_ = Mode::Scene;
  bool prepared_ = false;
  float sourceShade_ = 0, targetShade_ = 0;
};
} // namespace dnx
