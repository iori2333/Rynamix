#include "dnx/animation.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace dnx {
namespace {
Interpolation interpolation(std::string_view name) {
  if (name == "step")
    return Interpolation::Step;
  if (name == "linear")
    return Interpolation::Linear;
  if (name == "easeInQuad")
    return Interpolation::EaseInQuad;
  if (name == "sqrt")
    return Interpolation::Sqrt;
  if (name == "smoothStep")
    return Interpolation::SmoothStep;
  if (name == "hermite")
    return Interpolation::Hermite;
  throw std::invalid_argument("unknown interpolation: " + std::string(name));
}
float number(const nlohmann::json &data) {
  if (!data.is_number())
    throw std::invalid_argument("expected numeric animation value");
  const auto value = data.get<float>();
  if (!std::isfinite(value))
    throw std::invalid_argument("non-finite animation value");
  return value;
}
} // namespace

float smoothStep(double progress) {
  const float t = static_cast<float>(std::clamp(progress, 0., 1.));
  return t * t * (3 - 2 * t);
}

AnimationTrack::Curve AnimationTrack::Curve::read(const nlohmann::json &data,
                                                  double duration) {
  Curve curve;
  if (data.is_number()) {
    curve.constant = number(data);
    return curve;
  }
  curve.mode = interpolation(data.value("interpolation", "linear"));
  const auto &keys = data.at("keys");
  if (!keys.is_array() || keys.empty())
    throw std::invalid_argument("empty animation curve");
  for (const auto &item : keys) {
    const bool hermite = curve.mode == Interpolation::Hermite;
    if (!item.is_array() || item.size() != (hermite ? 4u : 2u) ||
        !item.at(0).is_number())
      throw std::invalid_argument("invalid keyframe");
    Key key{item.at(0).get<double>(), number(item.at(1))};
    if (!(key.time >= 0 && key.time <= duration) ||
        (!curve.keys.empty() && key.time <= curve.keys.back().time))
      throw std::invalid_argument("key time outside clip or out of order");
    if (hermite) {
      key.inSlope = number(item.at(2));
      key.outSlope = number(item.at(3));
    }
    curve.keys.push_back(key);
  }
  return curve;
}

float AnimationTrack::Curve::sample(double time) const {
  if (keys.empty())
    return constant;
  if (!std::isfinite(time) || time <= keys.front().time)
    return keys.front().value;
  if (time >= keys.back().time)
    return keys.back().value;
  const auto right = std::ranges::upper_bound(keys, time, {}, &Key::time);
  const auto &a = *std::prev(right), &b = *right;
  if (mode == Interpolation::Step)
    return a.value;
  const double span = b.time - a.time;
  float t = static_cast<float>((time - a.time) / span);
  if (mode == Interpolation::Hermite) {
    const float t2 = t * t, t3 = t2 * t, length = static_cast<float>(span);
    return (2 * t3 - 3 * t2 + 1) * a.value +
           (t3 - 2 * t2 + t) * length * a.outSlope +
           (-2 * t3 + 3 * t2) * b.value + (t3 - t2) * length * b.inSlope;
  }
  if (mode == Interpolation::EaseInQuad)
    t *= t;
  if (mode == Interpolation::Sqrt)
    t = std::sqrt(t);
  if (mode == Interpolation::SmoothStep)
    t = smoothStep(t);
  return std::lerp(a.value, b.value, t);
}

AnimationTrack AnimationTrack::read(const nlohmann::json &data,
                                    double duration) {
  AnimationTrack track;
  track.range_ = data.contains("min") || data.contains("max");
  if (track.range_)
    track.lower_ = Curve::read(data.at("min"), duration);
  track.upper_ = Curve::read(track.range_ ? data.at("max") : data, duration);
  return track;
}
float AnimationTrack::sample(double time, float random) const {
  const auto upper = upper_.sample(time);
  return range_ ? std::lerp(lower_.sample(time), upper, random) : upper;
}

void AnimationTrack::validateValues(float min, float max) const {
  const auto valid = [&](float value) { return value >= min && value <= max; };
  if (range_ || (upper_.keys.empty()
                     ? !valid(upper_.constant)
                     : !std::ranges::all_of(upper_.keys, valid, &Key::value)))
    throw std::invalid_argument(
        "expected a deterministic track with values in range");
}

void AnimationTrack::validateFrames(std::size_t imageCount) const {
  const auto valid = [&](float v) {
    return v >= 0 && v < imageCount && v == std::floor(v);
  };
  if (range_ ||
      (upper_.keys.empty()
           ? !valid(upper_.constant)
           : upper_.mode != Interpolation::Step ||
                 !std::ranges::all_of(upper_.keys, valid, &Key::value)))
    throw std::invalid_argument("frame track requires valid integer image "
                                "indices and step interpolation");
}

std::size_t AnimationClip::frame(double elapsed, bool reverse) const {
  double time = localTime(elapsed);
  // A reverse step switches on the same boundary as a forward step.
  if (reverse)
    time = std::nextafter(duration_ - time, -1.);
  const auto value = track("frame").sample(time);
  if (!(value >= 0 &&
        value < static_cast<float>(std::numeric_limits<std::size_t>::max())))
    throw std::out_of_range("invalid sprite index");
  return static_cast<std::size_t>(value);
}
AnimationClip AnimationClip::read(const nlohmann::json &data) {
  AnimationClip clip;
  if (!data.at("duration").is_number())
    throw std::invalid_argument("expected numeric animation duration");
  clip.duration_ = data.at("duration");
  clip.loop_ = data.value("loop", false);
  const auto &tracks = data.at("tracks");
  if (!std::isfinite(clip.duration_) || clip.duration_ <= 0 ||
      !tracks.is_object() || tracks.empty())
    throw std::invalid_argument("invalid animation clip");
  for (const auto &[name, value] : tracks.items())
    clip.tracks_.emplace(name, AnimationTrack::read(value, clip.duration_));
  return clip;
}
double AnimationClip::localTime(double elapsed) const {
  if (!std::isfinite(elapsed))
    return 0;
  if (!loop_ || duration_ <= 0)
    return std::clamp(elapsed, 0., duration_);
  const auto time = std::fmod(elapsed, duration_);
  return time < 0 ? time + duration_ : time;
}
const AnimationTrack &AnimationClip::track(std::string_view name) const {
  const auto it = tracks_.find(name);
  if (it == tracks_.end())
    throw std::invalid_argument("missing animation track: " +
                                std::string(name));
  return it->second;
}
float AnimationClip::sample(std::string_view name, double elapsed) const {
  return track(name).sample(localTime(elapsed));
}

void AnimationPlayer::seek(double time) {
  if (!std::isfinite(time))
    throw std::invalid_argument("invalid animation time");
  previous_ = elapsed_ = time;
}
void AnimationPlayer::advance(double delta, double rate) {
  previous_ = elapsed_;
  if (!paused_)
    elapsed_ += delta * rate;
}
bool AnimationPlayer::crossed(double time, double period) const {
  if (elapsed_ < time || elapsed_ <= previous_)
    return false;
  if (previous_ < time)
    return true;
  return period > 0 && std::floor((elapsed_ - time) / period) >
                           std::floor((previous_ - time) / period);
}
} // namespace dnx
