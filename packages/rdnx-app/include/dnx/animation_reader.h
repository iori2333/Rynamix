#pragma once
#include "dnx/game/animation.h"
#include <nlohmann/json.hpp>

namespace dnx {
AnimationTrack readAnimationTrack(const nlohmann::json &data, double duration);
AnimationClip readAnimationClip(const nlohmann::json &data);
} // namespace dnx
