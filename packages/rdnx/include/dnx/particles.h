#pragma once

#include <nlohmann/json.hpp>

#include <dnx/render/particles.h>

namespace dnx {
struct AnimationAssets;
enum class ParticleMode { Continuous, Burst };

struct ParticleAsset {
  render::Texture texture;
  render::ParticleProfile profile;
};

render::ParticleProfile
readParticleProfile(const nlohmann::json &data,
                    ParticleMode mode = ParticleMode::Continuous,
                    const render::ParticleProfile *colorFallback = nullptr);
ParticleAsset readParticles(const AnimationAssets &assets,
                            ParticleMode mode = ParticleMode::Continuous);
void readParticleVariant(render::ParticleProfile &profile,
                         const nlohmann::json &data, ParticleMode mode);
} // namespace dnx
