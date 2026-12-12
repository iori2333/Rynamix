#pragma once
#include "dnx/render/animation.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace dnx {
class SceneTransition {
public:
  struct Profile {
    double fadeOut, fadeIn;
    bool keepBackground;
  };
  static constexpr Profile scene{.35, .45, false};
  static constexpr Profile menu{.18, .18, true};

  void begin(float sourceShade, float targetShade, Profile profile = scene) {
    player_.seek();
    phase_ = Phase::Out;
    prepared_ = false;
    profile_ = profile;
    sourceShade_ = sourceShade;
    targetShade_ = targetShade;
  }
  void reset() { phase_ = Phase::Idle; }
  bool active() const { return phase_ != Phase::Idle; }
  bool fadingOut() const { return phase_ == Phase::Out; }
  bool fadingIn() const { return phase_ == Phase::In; }
  bool keepsBackground() const { return active() && profile_.keepBackground; }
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
    if (phase_ == Phase::Out && player_.reached(profile_.fadeOut) &&
        (commitReady || keepsBackground())) {
      phase_ = Phase::Preparing;
      player_.seek();
      return true;
    }
    if (phase_ == Phase::In && player_.reached(profile_.fadeIn)) {
      phase_ = Phase::Idle;
    }
    return false;
  }
  float opacity() const {
    switch (phase_) {
    case Phase::Idle:
      return 1;
    case Phase::Out:
      return 1 - render::smoothStep(player_.elapsed() / profile_.fadeOut);
    case Phase::Preparing:
      return 0;
    case Phase::In:
      return render::smoothStep(player_.elapsed() / profile_.fadeIn);
    }
    std::unreachable();
  }
  float shade(float current) const {
    if (phase_ == Phase::Idle) {
      return current;
    }
    return phase_ == Phase::Out
               ? std::lerp(
                     sourceShade_, targetShade_,
                     render::smoothStep(player_.elapsed() / profile_.fadeOut))
               : targetShade_;
  }

private:
  enum class Phase { Idle, Out, Preparing, In };
  render::AnimationPlayer player_;
  Phase phase_ = Phase::Idle;
  Profile profile_ = scene;
  bool prepared_ = false;
  float sourceShade_ = 0, targetShade_ = 0;
};
} // namespace dnx
