#include <cmath>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include <dnx/animation_reader.h>

namespace dnx {
namespace {
render::Interpolation interpolation(std::string_view name) {
  if (name == "step") {
    return render::Interpolation::Step;
  }
  if (name == "linear") {
    return render::Interpolation::Linear;
  }
  if (name == "easeInQuad") {
    return render::Interpolation::EaseInQuad;
  }
  if (name == "sqrt") {
    return render::Interpolation::Sqrt;
  }
  if (name == "smoothStep") {
    return render::Interpolation::SmoothStep;
  }
  if (name == "hermite") {
    return render::Interpolation::Hermite;
  }
  throw std::invalid_argument("unknown interpolation: " + std::string(name));
}

float number(const nlohmann::json &data) {
  if (!data.is_number()) {
    throw std::invalid_argument("expected numeric animation value");
  }
  const auto value = data.get<float>();
  if (!std::isfinite(value)) {
    throw std::invalid_argument("non-finite animation value");
  }
  return value;
}

render::AnimationTrack::Curve readCurve(const nlohmann::json &data,
                                        double duration) {
  render::AnimationTrack::Curve curve;
  if (data.is_number()) {
    curve.constant = number(data);
    return curve;
  }
  curve.mode = interpolation(data.value("interpolation", "linear"));
  const auto &keys = data.at("keys");
  if (!keys.is_array() || keys.empty()) {
    throw std::invalid_argument("empty animation curve");
  }
  for (const auto &item : keys) {
    const bool hermite = curve.mode == render::Interpolation::Hermite;
    if (!item.is_array() || item.size() != (hermite ? 4u : 2u) ||
        !item.at(0).is_number()) {
      throw std::invalid_argument("invalid keyframe");
    }
    render::AnimationTrack::Key key{item.at(0).get<double>(),
                                    number(item.at(1))};
    if (!(key.time >= 0 && key.time <= duration) ||
        (!curve.keys.empty() && key.time <= curve.keys.back().time)) {
      throw std::invalid_argument("key time outside clip or out of order");
    }
    if (hermite) {
      key.inSlope = number(item.at(2));
      key.outSlope = number(item.at(3));
    }
    curve.keys.push_back(key);
  }
  return curve;
}

} // namespace

render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          double duration) {
  if (data.contains("min") || data.contains("max")) {
    return render::AnimationTrack(readCurve(data.at("min"), duration),
                                  readCurve(data.at("max"), duration));
  }
  return render::AnimationTrack(readCurve(data, duration));
}

render::AnimationClip readAnimationClip(const nlohmann::json &data) {
  if (!data.at("duration").is_number()) {
    throw std::invalid_argument("expected numeric animation duration");
  }
  const double duration = data.at("duration");
  const auto &tracks = data.at("tracks");
  if (!std::isfinite(duration) || duration <= 0 || !tracks.is_object() ||
      tracks.empty()) {
    throw std::invalid_argument("invalid animation clip");
  }
  render::AnimationClip::Tracks parsed;
  for (const auto &[name, value] : tracks.items()) {
    parsed.emplace(name, readAnimationTrack(value, duration));
  }
  return render::AnimationClip(duration, data.value("loop", false),
                               std::move(parsed));
}
} // namespace dnx
