#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

#include <dnx/render/particles.h>

namespace dnx::render {
namespace {
std::array<float, 3> rotate(std::array<float, 3> p,
                            const std::array<float, 4> &q) {
  const std::array cross{q[1] * p[2] - q[2] * p[1], q[2] * p[0] - q[0] * p[2],
                         q[0] * p[1] - q[1] * p[0]};
  const std::array twice{q[1] * cross[2] - q[2] * cross[1],
                         q[2] * cross[0] - q[0] * cross[2],
                         q[0] * cross[1] - q[1] * cross[0]};
  for (int i = 0; i < 3; ++i) {
    p[i] += 2 * (q[3] * cross[i] + twice[i]);
  }
  return p;
}
} // namespace

float ParticleProfile::scaledAmount(float amount, float width) const {
  return std::clamp(scaleWithWidth ? amount * width : amount, 0.f,
                    static_cast<float>(maxParticles));
}

int ParticleProfile::burstCount(float width) const {
  return static_cast<int>(scaledAmount(burst, width));
}

float ParticleProfile::emissionRate(float width) const {
  return scaledAmount(emission, width);
}

const std::array<float, 9> &ParticleProfile::randomValues(unsigned seed) const {
  // Direct mapping bounds memory even on a long chart or arbitrary seeking.
  // Only seed-derived values are cached; profile curves and emitter transforms
  // remain live and do not require invalidation.
  constexpr std::size_t capacity = 1024;
  if (randomSamples_.empty()) {
    randomSamples_.resize(capacity);
  }
  auto &sample = randomSamples_[seed % capacity];
  if (!sample.valid || sample.seed != seed) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> unit(0, 1);
    for (auto &value : sample.values) {
      value = unit(random);
    }
    sample.seed = seed;
    sample.valid = true;
  }
  return sample.values;
}

void ParticleProfile::append(std::vector<Sprite> &batch, float age,
                             unsigned seed, Point root, Point rootScale,
                             float sizeScale) const {
  const auto &random = randomValues(seed);
  const float lifetime = life.sample(0, random[0]);

  if (!(age >= 0 && age < lifetime)) {
    return;
  }

  const float progress = age / lifetime;
  const float r = random[1];
  const float angle = random[3] * 2 * std::numbers::pi_v<float>;
  const float startSpeed = speed.sample(0, random[4]);
  const bool radial = emitRadius[1] > 0;
  std::array<float, 3> v{};
  std::array<float, 3> p{};

  if (radial) {
    const float cosA = std::cos(angle), sinA = std::sin(angle);
    v = rotate({cosA * startSpeed, sinA * startSpeed, 0}, quaternion);
    const float spawnRadius =
        std::lerp(emitRadius[0], emitRadius[1], random[5]);
    p = rotate({cosA * spawnRadius, sinA * spawnRadius, 0}, quaternion);
  } else {
    const float z = random[2] * 2 - 1;
    const float radius = std::sqrt(1 - z * z);
    v = rotate({radius * std::cos(angle), radius * std::sin(angle), z},
               quaternion);
    for (auto &value : v) {
      value *= startSpeed;
    }
    p = rotate({(random[5] - .5f) * shape[0], (random[6] - .5f) * shape[1],
                (random[7] - .5f) * shape[2]},
               quaternion);
  }

  if (rootScale.x < 0) {
    v[0] = -v[0];
  }
  // Shape scaling mode (2) scales emission positions; velocity and billboard
  // size remain unscaled.
  // Offset is in playfield units, outside the width-scaled emitter.
  root.x += rootScale.x < 0 ? -offset.x : offset.x;
  root.y += offset.y;
  p[0] = root.x + (p[0] + position[0]) * rootScale.x;
  p[1] = root.y + (p[1] + position[1]) * rootScale.y;
  float elapsed = 0;

  // Static particles do not need per-frame integration.
  if (startSpeed != 0 || hasVelocity || hasLimit) {
    while (elapsed < age) {
      const float dt = std::min(1.f / 60.f, age - elapsed);
      const float t = (elapsed + dt) / lifetime;
      std::array<float, 3> added{};

      if (hasVelocity) {
        for (int axis = 0; axis < 3; ++axis) {
          added[axis] = velocity[axis].sample(t, r);
        }
        if (!worldVelocity) {
          added = rotate(added, quaternion);
          if (rootScale.x < 0) {
            added[0] = -added[0];
          }
        }
      }

      if (hasLimit) {
        if (separateLimit) {
          for (int axis = 0; axis < 3; ++axis) {
            const float bound = std::abs(limit[axis].sample(t, r));
            const float total = v[axis] + added[axis];
            if (std::abs(total) > bound) {
              v[axis] += (std::copysign(bound, total) - total) *
                         (1 - std::pow(1 - dampen, dt * 60));
            }
          }
        } else {
          float length = 0;
          for (int axis = 0; axis < 3; ++axis) {
            length += (v[axis] + added[axis]) * (v[axis] + added[axis]);
          }
          length = std::sqrt(length);
          const float bound = magnitude.sample(t, r);
          if (length > bound) {
            const float factor = std::lerp(1.f, bound / length,
                                           1 - std::pow(1 - dampen, dt * 60));
            for (int axis = 0; axis < 3; ++axis) {
              v[axis] = (v[axis] + added[axis]) * factor - added[axis];
            }
          }
        }
      }

      for (int axis = 0; axis < 3; ++axis) {
        p[axis] += (v[axis] + added[axis]) * dt;
      }

      elapsed += dt;
    }
  }

  Color color{
      colorTracks[0].sample(progress, r), colorTracks[1].sample(progress, r),
      colorTracks[2].sample(progress, r), colorTracks[3].sample(progress, r)};
  auto tint = startColor;

  if (randomStartColor) {
    const float blend = random[8];
    tint = {std::lerp(startColorMinimum.r, startColor.r, blend),
            std::lerp(startColorMinimum.g, startColor.g, blend),
            std::lerp(startColorMinimum.b, startColor.b, blend),
            std::lerp(startColorMinimum.a, startColor.a, blend)};
  }

  color.r *= tint.r;
  color.g *= tint.g;
  color.b *= tint.b;
  color.a *= tint.a;
  const float diameter = size.sample(0, r) * sizeCurve.sample(progress, r);
  const float rotationDegrees =
      (rotation.sample(0, r) + spin.sample(progress, r) * age) * 180 /
      std::numbers::pi_v<float>;

  batch.push_back({{p[0], p[1]},
                   {diameter * sizeScale, diameter * sizeScale},
                   {.5f, .5f},
                   rotationDegrees,
                   color});
}
} // namespace dnx::render
