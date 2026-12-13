#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dnx::render {
enum class Interpolation {
  Step,
  Linear,
  EaseInQuad,
  Sqrt,
  SmoothStep,
  Hermite
};

float smoothStep(double progress);

class AnimationTrack {
public:
  struct Key {
    double time;
    float value, inSlope = 0, outSlope = 0;
  };

  float sample(double time, float random = 0) const;
  void validateValues(float min, float max) const;
  void validateFrames(std::size_t imageCount) const;

  struct Curve {
    Interpolation mode = Interpolation::Linear;
    std::vector<Key> keys;
    float constant = 0;
    float sample(double time) const;
  };

  AnimationTrack() = default;
  explicit AnimationTrack(Curve curve) : upper_(std::move(curve)) {}

  AnimationTrack(Curve lower, Curve upper)
      : lower_(std::move(lower)), upper_(std::move(upper)), range_(true) {}

private:
  Curve lower_, upper_;
  bool range_ = false;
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
