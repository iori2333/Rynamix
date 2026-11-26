#pragma once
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
    elapsed_ = 0;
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
        elapsed_ = 0;
      }
      return false;
    }
    elapsed_ += dt;
    if (phase_ == Phase::Out && elapsed_ >= fadeOutDuration() &&
        (commitReady || keepsBackground())) {
      phase_ = Phase::Preparing;
      elapsed_ = 0;
      return true;
    }
    if (phase_ == Phase::In && elapsed_ >= fadeInDuration()) {
      phase_ = Phase::Idle;
    }
    return false;
  }
  float opacity() const {
    switch (phase_) {
    case Phase::Idle:
      return 1;
    case Phase::Out:
      return 1 - ease(elapsed_ / fadeOutDuration());
    case Phase::Preparing:
      return 0;
    case Phase::In:
      return ease(elapsed_ / fadeInDuration());
    }
    std::unreachable();
  }
  float shade(float current) const {
    if (phase_ == Phase::Idle) {
      return current;
    }
    return phase_ == Phase::Out ? std::lerp(sourceShade_, targetShade_,
                                            ease(elapsed_ / fadeOutDuration()))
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
  static float ease(double t) {
    const float p = static_cast<float>(std::clamp(t, 0.0, 1.0));
    return p * p * (3 - 2 * p);
  }
  double elapsed_ = 0;
  Phase phase_ = Phase::Idle;
  Mode mode_ = Mode::Scene;
  bool prepared_ = false;
  float sourceShade_ = 0, targetShade_ = 0;
};
} // namespace dnx
