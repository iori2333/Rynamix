#pragma once

#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <dnx/render/color.h>

namespace dnx::render {
enum class Interpolation {
  Step,
  Linear,
  SmoothStep,
  EaseInQuad,
  EaseOutQuad,
  EaseInOutQuad,
  EaseInCubic,
  EaseOutCubic,
  EaseInOutCubic,
  EaseOutBack,
  Sqrt,
  Hermite
};

enum class TrackClock { Local, Clip };

float smoothStep(double progress);
float applyEase(Interpolation mode, float t);

class AnimationTrack {
public:
  struct Key {
    double time = 0;
    float value = 0, inSlope = 0, outSlope = 0;
    std::optional<Interpolation> ease = std::nullopt;
  };

  struct Curve {
    Interpolation mode = Interpolation::Linear;
    std::vector<Key> keys;
    float constant = 0;
    float sample(double time) const;
  };

  struct Envelope {
    double fadeIn = 0;
    double fadeOut = 0;
    double span = 1;
    float peak = 1;
    float base = 0;
    float sample(double time) const;
  };

  struct Wave {
    enum class Kind { Sine, Cosine, Triangle };
    Kind kind = Kind::Sine;
    double period = 1;
    float amp = 1;
    float base = 0;
    double phase = 0;
    TrackClock clock = TrackClock::Clip;
    float sample(double time) const;
  };

  struct Pulse {
    double every = 1;
    double duty = .32;
    double attack = .25;
    float amp = 1;
    float base = 0;
    double offset = 0;
    int stagger = 1;
    TrackClock clock = TrackClock::Clip;
    float sample(double time, float random = 0) const;
  };

  struct Compose {
    enum class Op { Add, Mul };
    Op op = Op::Add;
    std::vector<AnimationTrack> terms;
  };

  using Expr = std::variant<Envelope, Wave, Pulse, Compose>;

  AnimationTrack() = default;
  explicit AnimationTrack(Curve curve) : upper_(std::move(curve)) {}

  AnimationTrack(Curve lower, Curve upper)
      : lower_(std::move(lower)), upper_(std::move(upper)), range_(true) {}

  AnimationTrack(AnimationTrack lower, AnimationTrack upper);

  static AnimationTrack constant(float value);
  static AnimationTrack range(float minValue, float maxValue);
  static AnimationTrack envelope(Envelope value);
  static AnimationTrack wave(Wave value);
  static AnimationTrack pulse(Pulse value);
  static AnimationTrack compose(Compose::Op op,
                                std::vector<AnimationTrack> terms);

  float sample(double time, float random = 0) const {
    return sampleAt(time, time, random);
  }
  float sampleAt(double localTime, double clipTime, float random = 0) const;

  bool isConstant() const {
    return !range_ && !expr_ && !rangeExpr_ && upper_.keys.empty();
  }
  bool isTimeInvariant() const {
    return !expr_ && !rangeExpr_ && upper_.keys.empty() &&
           (!range_ || lower_.keys.empty());
  }
  bool isRange() const { return range_; }
  float constantValue() const { return upper_.constant; }
  float invariantValue(float random = 0) const {
    return range_ ? std::lerp(lower_.constant, upper_.constant, random)
                  : upper_.constant;
  }

  void validateFrames(std::size_t imageCount) const;

private:
  struct RangeExpr;

  Curve lower_, upper_;
  std::shared_ptr<const Expr> expr_;
  std::shared_ptr<const RangeExpr> rangeExpr_;
  bool range_ = false;
};

struct ColorTrack {
  AnimationTrack r = AnimationTrack::constant(1);
  AnimationTrack g = AnimationTrack::constant(1);
  AnimationTrack b = AnimationTrack::constant(1);
  AnimationTrack a = AnimationTrack::constant(1);

  static ColorTrack constant(Color c);
  static ColorTrack between(Color low, Color high);

  Color sample(double time, float random = 0) const {
    return sampleAt(time, time, random);
  }
  Color sampleAt(double localTime, double clipTime, float random = 0) const {
    return {r.sampleAt(localTime, clipTime, random),
            g.sampleAt(localTime, clipTime, random),
            b.sampleAt(localTime, clipTime, random),
            a.sampleAt(localTime, clipTime, random)};
  }

  bool isConstant() const {
    return r.isConstant() && g.isConstant() && b.isConstant() && a.isConstant();
  }
};

// Times are in the caller's domain: seconds, bars or normalized particle life.
class AnimationClip {
public:
  using Tracks = std::map<std::string, AnimationTrack, std::less<>>;
  AnimationClip() = default;

  AnimationClip(double duration, bool loop, Tracks tracks)
      : duration_(duration), loop_(loop), tracks_(std::move(tracks)) {}

  std::size_t frame(double elapsed, bool reverse = false) const;
  double duration() const { return duration_; }
  bool loops() const { return loop_; }
  void setLoop(bool loop) { loop_ = loop; }
  double localTime(double elapsed) const;
  const auto &tracks() const { return tracks_; }
  const AnimationTrack &track(std::string_view name) const;
  float sample(std::string_view name, double elapsed) const;

private:
  double duration_ = 0;
  bool loop_ = false;
  Tracks tracks_;
};

// Keep absolute time for cycle events and media clocks. Only sampling wraps.
class AnimationPlayer {
public:
  void seek(double time = 0);
  void pause(bool paused) { paused_ = paused; }
  void advance(double delta, double rate = 1);
  double elapsed() const { return elapsed_; }
  bool reached(double time) const { return elapsed_ >= time; }
  bool crossed(double time, double period = 0) const;

  float sample(const AnimationClip &clip, std::string_view name) const {
    return clip.sample(name, elapsed_);
  }

private:
  double elapsed_ = 0, previous_ = 0;
  bool paused_ = false;
};
} // namespace dnx::render
