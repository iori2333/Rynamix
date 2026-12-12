#include "dnx/particles.h"
#include "animation_values.h"
#include "dnx/animation_reader.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numbers>
#include <random>

namespace dnx {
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
ParticleProfile ParticleProfile::read(const AnimationAssets &assets,
                                      ParticleMode mode) {
  const auto &data = assets.definition;
  ParticleProfile p;
  p.texture = assets.textures.at("particle");
  const auto clip = readAnimationClip(data);
  if (clip.duration() != 1 || clip.loops())
    throw std::invalid_argument("particle tracks use normalized lifetime");
  p.life = clip.track("life");
  p.maxLife = std::max(p.life.sample(0), p.life.sample(0, 1));
  p.speed = clip.track("speed");
  p.size = clip.track("size");
  p.rotation = clip.track("rotation");
  p.sizeCurve = clip.track("sizeScale");
  p.spin = clip.track("spin");
  p.magnitude = clip.track("magnitude");
  for (std::size_t i = 0; i < 3; ++i) {
    p.velocity[i] = clip.track(std::string("velocity.") + "xyz"[i]);
    p.limit[i] = clip.track(std::string("limit.") + "xyz"[i]);
  }
  for (std::size_t i = 0; i < 4; ++i)
    p.colorTracks[i] = clip.track(std::string("color.") + "rgba"[i]);
  const auto color = [](const auto &rgba) -> SDL_FColor {
    return {rgba.at(0), rgba.at(1), rgba.at(2), rgba.at(3)};
  };
  p.startColor = color(data.at("startColor"));
  p.randomStartColor = data.contains("startColorMinimum");
  p.startColorMinimum =
      p.randomStartColor ? color(data.at("startColorMinimum")) : p.startColor;
  p.hasVelocity = data.at("velocityEnabled");
  p.worldVelocity = data.at("worldVelocity");
  p.hasLimit = data.at("limitEnabled");
  p.separateLimit = data.at("separateLimit");
  p.dampen = data.at("dampen");
  data.at("shape").get_to(p.shape);
  p.readTransform(data.at("transform"));
  if (!data.contains(mode == ParticleMode::Burst ? "burst" : "emission"))
    throw std::invalid_argument("missing particle emission");
  p.readEmission(data, mode);
  if (!(p.maxLife > 0 && p.maxLife <= 30))
    throw std::invalid_argument("invalid particle profile");
  return p;
}
void ParticleProfile::readEmission(const nlohmann::json &data,
                                   ParticleMode mode) {
  scaleWithWidth = data.value("scaleWithWidth", scaleWithWidth);
  if (mode == ParticleMode::Burst) {
    burst = data.value("burst", burst);
    if (data.contains("referenceWidth"))
      referenceWidth = animation::number(data.at("referenceWidth"), 1);
  } else {
    emission = data.value("emission", emission);
    releaseDuration = data.value("releaseDuration", releaseDuration);
  }
  if (!(burst >= 0 && burst <= maxParticles && emission >= 0 &&
        emission <= maxParticles && releaseDuration >= 0 &&
        releaseDuration <= 30))
    throw std::invalid_argument("invalid particle emission");
}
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
void ParticleProfile::readTransform(const nlohmann::json &data) {
  data.at("position").get_to(position);
  data.at("rotation").get_to(quaternion);
  offset =
      data.contains("offset") ? animation::point(data.at("offset")) : Point{};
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
void ParticleProfile::draw(Renderer &renderer, float age, unsigned seed,
                           Point root, Point rootScale, float sizeScale,
                           render::BlendMode blend) const {
  const auto &random = randomValues(seed);
  const float lifetime = life.sample(0, random[0]);
  if (!(age >= 0 && age < lifetime)) {
    return;
  }
  const float progress = age / lifetime;
  const float r = random[1];
  const float z = random[2] * 2 - 1,
              angle = random[3] * 2 * std::numbers::pi_v<float>;
  const float radius = std::sqrt(1 - z * z);
  auto v = rotate({radius * std::cos(angle), radius * std::sin(angle), z},
                  quaternion);
  const float startSpeed = speed.sample(0, random[4]);
  for (auto &value : v) {
    value *= startSpeed;
  }
  if (rootScale.x < 0) {
    v[0] = -v[0];
  }
  auto p = rotate({(random[5] - .5f) * shape[0], (random[6] - .5f) * shape[1],
                   (random[7] - .5f) * shape[2]},
                  quaternion);
  // Shape scaling mode (2) scales emission positions; velocity and billboard
  // size remain unscaled.
  // Offset is in playfield units, outside the width-scaled emitter.
  root.x += rootScale.x < 0 ? -offset.x : offset.x;
  root.y += offset.y;
  p[0] = root.x + (p[0] + position[0]) * rootScale.x;
  p[1] = root.y + (p[1] + position[1]) * rootScale.y;
  float elapsed = 0;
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
          const float factor =
              std::lerp(1.f, bound / length, 1 - std::pow(1 - dampen, dt * 60));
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
  SDL_FColor color{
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
  renderer.drawSprite(
      *texture, {p[0], p[1]}, {diameter * sizeScale, diameter * sizeScale},
      {.5f, .5f}, rotationDegrees, {color.r, color.g, color.b, color.a}, blend);
}
} // namespace dnx
