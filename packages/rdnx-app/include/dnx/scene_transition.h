#pragma once
#include <algorithm>
#include <cmath>
#include <utility>

namespace dnx {
class SceneTransition {
public:
  static constexpr double outDuration = .35, inDuration = .45;
  void begin(float sourceShade, float targetShade) {
    elapsed_ = 0;
    phase_ = Phase::Out;
    prepared_ = false;
    sourceShade_ = sourceShade;
    targetShade_ = targetShade;
  }
  void reset() { phase_ = Phase::Idle; }
  bool active() const { return phase_ != Phase::Idle; }
  bool fadingOut() const { return phase_ == Phase::Out; }
  bool fadingIn() const { return phase_ == Phase::In; }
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
    if (phase_ == Phase::Out && elapsed_ >= outDuration && commitReady) {
      phase_ = Phase::Preparing;
      elapsed_ = 0;
      return true;
    }
    if (phase_ == Phase::In && elapsed_ >= inDuration) {
      phase_ = Phase::Idle;
    }
    return false;
  }
  float opacity() const {
    switch (phase_) {
    case Phase::Idle:
      return 1;
    case Phase::Out:
      return 1 - ease(elapsed_ / outDuration);
    case Phase::Preparing:
      return 0;
    case Phase::In:
      return ease(elapsed_ / inDuration);
    }
    std::unreachable();
  }
  float shade(float current) const {
    if (phase_ == Phase::Idle) {
      return current;
    }
    return phase_ == Phase::Out ? std::lerp(sourceShade_, targetShade_,
                                            ease(elapsed_ / outDuration))
                                : targetShade_;
  }

private:
  enum class Phase { Idle, Out, Preparing, In };
  static float ease(double t) {
    const float p = static_cast<float>(std::clamp(t, 0.0, 1.0));
    return p * p * (3 - 2 * p);
  }
  double elapsed_ = 0;
  Phase phase_ = Phase::Idle;
  bool prepared_ = false;
  float sourceShade_ = 0, targetShade_ = 0;
};
} // namespace dnx
