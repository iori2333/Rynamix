#pragma once
#include "dnx/animation.h"
#include "dnx/render.h"
#include <array>
#include <nlohmann/json.hpp>
#include <vector>

namespace dnx {
struct AnimationAssets;
struct ParticleProfile {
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
  float dampen = 0, emission = 0, maxLife = 0;
  static ParticleProfile read(const AnimationAssets &assets);
  void readTransform(const nlohmann::json &data);
  void draw(Renderer &renderer, float age, unsigned seed, Point root,
            Point rootScale, float sizeScale = 1) const;

private:
  struct RandomSample {
    unsigned seed = 0;
    bool valid = false;
    std::array<float, 9> values;
  };
  const std::array<float, 9> &randomValues(unsigned seed) const;
  mutable std::vector<RandomSample> randomSamples_;
};
} // namespace dnx
