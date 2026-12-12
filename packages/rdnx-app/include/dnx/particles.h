#pragma once
#include "dnx/game/animation.h"
#include "dnx/render.h"
#include <array>
#include <nlohmann/json.hpp>
#include <vector>

namespace dnx {
struct AnimationAssets;
enum class ParticleMode { Continuous, Burst };
struct ParticleProfile {
  static constexpr int maxParticles = 4096;
  std::shared_ptr<Texture> texture;
  AnimationTrack life, speed, size, rotation, spin, magnitude;
  std::array<AnimationTrack, 3> velocity, limit;
  std::array<AnimationTrack, 4> colorTracks;
  SDL_FColor startColor{}, startColorMinimum{};
  bool randomStartColor = false;
  std::array<float, 3> shape{}, position{};
  std::array<float, 4> quaternion{};
  bool hasVelocity = false, worldVelocity = false, hasLimit = false,
       separateLimit = false;
  AnimationTrack sizeCurve;
  Point offset{};
  float dampen = 0, maxLife = 0;
  float burst = 0, emission = 0, releaseDuration = 0;
  float referenceWidth = 0;
  bool scaleWithWidth = false;
  static ParticleProfile read(const AnimationAssets &assets,
                              ParticleMode mode = ParticleMode::Continuous);
  void readEmission(const nlohmann::json &data, ParticleMode mode);
  int burstCount(float width) const;
  float emissionRate(float width) const;
  void readTransform(const nlohmann::json &data);
  void draw(Renderer &renderer, float age, unsigned seed, Point root,
            Point rootScale, float sizeScale = 1,
            render::BlendMode blend = render::BlendMode::Add) const;

private:
  float scaledAmount(float amount, float width) const;
  struct RandomSample {
    unsigned seed = 0;
    bool valid = false;
    std::array<float, 9> values;
  };
  const std::array<float, 9> &randomValues(unsigned seed) const;
  mutable std::vector<RandomSample> randomSamples_;
};
} // namespace dnx
