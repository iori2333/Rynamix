#pragma once
#include "dnx/render/animation.h"
#include <nlohmann/json.hpp>

namespace dnx {
render::AnimationTrack readAnimationTrack(const nlohmann::json &data,
                                          double duration);
render::AnimationClip readAnimationClip(const nlohmann::json &data);
} // namespace dnx
