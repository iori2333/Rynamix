#pragma once

#include <nlohmann/json.hpp>

#include <dnx/render/animation.h>

namespace dnx {
struct TrackContext {
  double duration = 1;
  double bpm = 0;
  bool unbounded = false;
};

double readTimeValue(const nlohmann::json &data, double bpm = 0);
render::Color readColorValue(const nlohmann::json &data);
render::ColorTrack readColorTrack(const nlohmann::json &data,
                                  TrackContext ctx = {});
render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          TrackContext ctx = {});
render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          double duration);
} // namespace dnx
