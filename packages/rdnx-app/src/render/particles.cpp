#include "dnx/particles.h"
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numbers>
#include <random>

namespace dnx {
namespace {
enum class StartColorMode { TwoColors = 2 };

float curve(const std::vector<ParticleCurve::Key> &keys, float t) {
  if (t <= keys.front().time) {
    return keys.front().value;
  }
  if (t >= keys.back().time) {
    return keys.back().value;
  }
  const auto right =
      std::ranges::upper_bound(keys, t, {}, &ParticleCurve::Key::time);
  const auto &b = *right;
  const auto &a = *std::prev(right);
  const float duration = b.time - a.time;
  const float u = (t - a.time) / duration, u2 = u * u, u3 = u2 * u;
  return (2 * u3 - 3 * u2 + 1) * a.value +
         (u3 - 2 * u2 + u) * duration * a.outSlope +
         (-2 * u3 + 3 * u2) * b.value + (u3 - u2) * duration * b.inSlope;
}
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
ParticleCurve ParticleCurve::read(const nlohmann::json &data) {
  ParticleCurve result;
  result.mode = data.at("minMaxState").get<Mode>();
  result.scalar = data.at("scalar");
  result.minimum = data.at("minScalar");
  auto read = [](const auto &data, auto &output) {
    for (const auto &k : data.at("m_Curve")) {
      output.push_back(
          Key{k.at("time"), k.at("value"), k.at("inSlope"), k.at("outSlope")});
    }
  };
  read(data.at("maxCurve"), result.upper);
  read(data.at("minCurve"), result.lower);
  if (!std::ranges::is_sorted(result.upper, {}, &Key::time) ||
      !std::ranges::is_sorted(result.lower, {}, &Key::time))
    throw std::invalid_argument("unordered particle curve");
  if ((result.mode == Mode::Curve || result.mode == Mode::TwoCurves) &&
      (result.upper.empty() ||
       (result.mode == Mode::TwoCurves && result.lower.empty())))
    throw std::invalid_argument("empty particle curve");
  return result;
}
float ParticleCurve::sample(float t, float random) const {
  switch (mode) {
  case Mode::Curve:
    return scalar * curve(upper, t);
  case Mode::TwoCurves:
    return scalar * std::lerp(curve(lower, t), curve(upper, t), random);
  case Mode::TwoConstants:
    return std::lerp(minimum, scalar, random);
  case Mode::Constant:
  default:
    return scalar;
  }
}
ParticleProfile ParticleProfile::read(const nlohmann::json &data) {
  ParticleProfile p;
  const auto &initial = data.at("InitialModule");
  p.life = ParticleCurve::read(initial.at("startLifetime"));
  p.maxLife = p.life.scalar;
  p.speed = ParticleCurve::read(initial.at("startSpeed"));
  p.size = ParticleCurve::read(initial.at("startSize"));
  p.rotation = ParticleCurve::read(initial.at("startRotation"));
  const auto &color = initial.at("startColor").at("maxColor");
  p.startColor = {color.at("r"), color.at("g"), color.at("b"), color.at("a")};
  const auto &minimum = initial.at("startColor").at("minColor");
  p.startColorMinimum = {minimum.at("r"), minimum.at("g"), minimum.at("b"),
                         minimum.at("a")};
  p.randomStartColor =
      initial.at("startColor").at("minMaxState").get<StartColorMode>() ==
      StartColorMode::TwoColors;
  const auto &gradient =
      data.at("ColorModule").at("gradient").at("maxGradient");
  for (int i = 0; i < gradient.at("m_NumColorKeys").get<int>(); ++i) {
    const auto &c = gradient.at("key" + std::to_string(i));
    p.colors.push_back(
        {gradient.at("ctime" + std::to_string(i)).get<float>() / 65535,
         {c.at("r"), c.at("g"), c.at("b"), 1}});
  }
  for (int i = 0; i < gradient.at("m_NumAlphaKeys").get<int>(); ++i) {
    p.alphas.push_back(
        {gradient.at("atime" + std::to_string(i)).get<float>() / 65535,
         gradient.at("key" + std::to_string(i)).at("a")});
  }
  const auto &velocity = data.at("VelocityModule");
  const auto &limit = data.at("ClampVelocityModule");
  p.hasVelocity = velocity.at("enabled");
  p.worldVelocity = velocity.at("inWorldSpace");
  p.hasLimit = limit.at("enabled");
  p.separateLimit = limit.at("separateAxis");
  p.dampen = limit.at("dampen");
  p.magnitude = ParticleCurve::read(limit.at("magnitude"));
  int index = 0;
  for (const auto axis : {"x", "y", "z"}) {
    p.velocity[index] = ParticleCurve::read(velocity.at(axis));
    p.limit[index] = ParticleCurve::read(limit.at(axis));
    p.shape[index] = data.at("ShapeModule").at("m_Scale").at(axis);
    ++index;
  }
  p.readTransform(data);
  p.hasSizeCurve = data.at("SizeModule").at("enabled");
  p.sizeCurve = ParticleCurve::read(data.at("SizeModule").at("curve"));
  p.spin = ParticleCurve::read(data.at("RotationModule").at("curve"));
  if (!data.at("RotationModule").at("enabled").get<bool>()) {
    p.spin.scalar = 0;
  }
  p.emission = data.at("EmissionModule").at("rateOverTime").at("scalar");
  if (p.colors.empty() || p.alphas.empty() ||
      !(p.maxLife > 0 && p.maxLife <= 30) ||
      !(p.emission >= 0 && p.emission <= 4096))
    throw std::invalid_argument("invalid particle profile");
  return p;
}
void ParticleProfile::readTransform(const nlohmann::json &data) {
  const auto &translation = data.at("position");
  const auto &rotation = data.at("rotation");
  position = {translation.at("x"), translation.at("y"), translation.at("z")};
  quaternion = {rotation.at("x"), rotation.at("y"), rotation.at("z"),
                rotation.at("w")};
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
void ParticleProfile::draw(Renderer &renderer, const Texture &texture,
                           float age, unsigned seed, Point root,
                           Point rootScale, float sizeScale) const {
  const auto &random = randomValues(seed);
  const float lifetime = life.sample(0, random[0]);
  if (age >= lifetime) {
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
  auto color = colors.front().color;
  for (std::size_t i = 1; i < colors.size(); ++i) {
    const auto &a = colors[i - 1];
    const auto &b = colors[i];
    const float t =
        std::clamp((progress - a.time) / (b.time - a.time), 0.f, 1.f);
    color = {std::lerp(a.color.r, b.color.r, t),
             std::lerp(a.color.g, b.color.g, t),
             std::lerp(a.color.b, b.color.b, t), 1};
    if (progress <= b.time) {
      break;
    }
  }
  float alpha = alphas.front().alpha;
  for (std::size_t i = 1; i < alphas.size(); ++i) {
    const auto &a = alphas[i - 1];
    const auto &b = alphas[i];
    alpha = std::lerp(
        a.alpha, b.alpha,
        std::clamp((progress - a.time) / (b.time - a.time), 0.f, 1.f));
    if (progress <= b.time) {
      break;
    }
  }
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
  color.a = alpha * tint.a;
  float diameter = size.sample(0, r);
  if (hasSizeCurve) {
    diameter *= sizeCurve.sample(progress, r);
  }
  const float rotationDegrees =
      (rotation.sample(0, r) + spin.sample(progress, r) * age) * 180 /
      std::numbers::pi_v<float>;
  renderer.drawWorldTexture(texture, {p[0], p[1]},
                            {diameter * sizeScale, diameter * sizeScale},
                            {.5f, .5f}, rotationDegrees, color);
}
} // namespace dnx
