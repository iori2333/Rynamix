#include "dnx/animation_reader.h"
#include <cmath>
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
AnimationTrack::Curve readCurve(const nlohmann::json &data, double duration) {
  AnimationTrack::Curve curve;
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
    AnimationTrack::Key key{item.at(0).get<double>(), number(item.at(1))};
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

} // namespace

AnimationTrack readAnimationTrack(const nlohmann::json &data, double duration) {
  if (data.contains("min") || data.contains("max"))
    return AnimationTrack(readCurve(data.at("min"), duration),
                          readCurve(data.at("max"), duration));
  return AnimationTrack(readCurve(data, duration));
}

AnimationClip readAnimationClip(const nlohmann::json &data) {
  if (!data.at("duration").is_number())
    throw std::invalid_argument("expected numeric animation duration");
  const double duration = data.at("duration");
  const auto &tracks = data.at("tracks");
  if (!std::isfinite(duration) || duration <= 0 || !tracks.is_object() ||
      tracks.empty())
    throw std::invalid_argument("invalid animation clip");
  AnimationClip::Tracks parsed;
  for (const auto &[name, value] : tracks.items())
    parsed.emplace(name, readAnimationTrack(value, duration));
  return AnimationClip(duration, data.value("loop", false), std::move(parsed));
}
} // namespace dnx
