#pragma once

#include <nlohmann/json.hpp>

#include <dnx/render/animation.h>

namespace dnx {
render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          double duration);
render::AnimationClip readAnimationClip(const nlohmann::json &data);
} // namespace dnx
