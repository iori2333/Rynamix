#pragma once
#include "dnx/render/particles.h"
#include <nlohmann/json.hpp>

namespace dnx {
struct AnimationAssets;
enum class ParticleMode { Continuous, Burst };
struct ParticleAsset {
  render::Texture texture;
  render::ParticleProfile profile;
};
ParticleAsset readParticles(const AnimationAssets &assets,
                            ParticleMode mode = ParticleMode::Continuous);
void readParticleVariant(render::ParticleProfile &profile,
                         const nlohmann::json &data, ParticleMode mode);
} // namespace dnx
