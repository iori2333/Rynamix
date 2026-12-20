#pragma once

#include <array>

#include <dnx/render/animation.h>
#include <dnx/render/canvas.h>

namespace dnx::render {
struct ParticleProfile {
  static constexpr int maxParticles = 4096;
  AnimationTrack life, speed, size, rotation, spin, magnitude;
  std::array<AnimationTrack, 3> velocity, limit;
  std::array<AnimationTrack, 4> colorTracks;
  Color startColor{}, startColorMinimum{};
  bool randomStartColor = false;
  std::array<float, 3> shape{}, position{};
  std::array<float, 2> emitRadius{};
  std::array<float, 4> quaternion{};
  bool hasVelocity = false, worldVelocity = false, hasLimit = false,
       separateLimit = false;
  AnimationTrack sizeCurve;
  Point offset{};
  float dampen = 0, maxLife = 0;
  float burst = 0, emission = 0, releaseDuration = 0;
  float referenceWidth = 0;
  bool scaleWithWidth = false;
  int burstCount(float width) const;
  float emissionRate(float width) const;
  void append(std::vector<Sprite> &batch, float age, unsigned seed, Point root,
              Point rootScale, float sizeScale = 1) const;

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
} // namespace dnx::render
