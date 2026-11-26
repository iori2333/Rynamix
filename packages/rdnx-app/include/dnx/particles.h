#pragma once
#include "dnx/render.h"
#include <array>
#include <nlohmann/json.hpp>
#include <vector>

namespace dnx {
struct ParticleCurve {
  enum class Mode { Constant = 0, Curve = 1, TwoCurves = 2, TwoConstants = 3 };
  struct Key {
    float time, value, inSlope, outSlope;
  };
  Mode mode = Mode::Constant;
  float scalar = 0, minimum = 0;
  std::vector<Key> upper, lower;
  static ParticleCurve read(const nlohmann::json &data);
  float sample(float time, float random) const;
};
struct ParticleProfile {
  ParticleCurve life, speed, size, rotation, spin;
  std::array<ParticleCurve, 3> velocity, limit;
  ParticleCurve magnitude;
  struct ColorKey {
    float time;
    SDL_FColor color;
  };
  struct AlphaKey {
    float time, alpha;
  };
  std::vector<ColorKey> colors;
  std::vector<AlphaKey> alphas;
  SDL_FColor startColor{}, startColorMinimum{};
  bool randomStartColor = false;
  std::array<float, 3> shape{}, position{};
  std::array<float, 4> quaternion{};
  bool hasVelocity = false, worldVelocity = false, hasLimit = false,
       separateLimit = false;
  bool hasSizeCurve = false;
  ParticleCurve sizeCurve;
  float dampen = 0, emission = 0, maxLife = 0;
  static ParticleProfile read(const nlohmann::json &data);
  void readTransform(const nlohmann::json &data);
  void draw(Renderer &renderer, const Texture &texture, float age,
            unsigned seed, Point root, Point rootScale,
            float sizeScale = 1) const;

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
