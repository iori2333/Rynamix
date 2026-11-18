#include "bga_particles.h"
#include "dnx/bga.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <numbers>
#include <random>
#include <unordered_map>

namespace dnx {
namespace {
struct Gradient {
  struct Key {
    float time;
    glm::vec4 value;
  };
  std::vector<Key> colors, alpha;
  static Gradient read(const nlohmann::json &data) {
    Gradient result;
    for (int i = 0; i < data.at("m_NumColorKeys").get<int>(); ++i) {
      const auto &value = data.at("key" + std::to_string(i));
      result.colors.push_back(
          {data.at("ctime" + std::to_string(i)).get<float>() / 65535.f,
           {value.at("r"), value.at("g"), value.at("b"), 1}});
    }
    for (int i = 0; i < data.at("m_NumAlphaKeys").get<int>(); ++i) {
      result.alpha.push_back(
          {data.at("atime" + std::to_string(i)).get<float>() / 65535.f,
           glm::vec4(data.at("key" + std::to_string(i)).at("a").get<float>())});
    }
    return result;
  }
  glm::vec4 sample(float time) const {
    const auto evaluate = [&](const auto &keys) {
      if (keys.empty()) {
        return glm::vec4(1);
      }
      const auto right = std::ranges::upper_bound(keys, time, {}, &Key::time);
      if (right == keys.begin()) {
        return right->value;
      }
      const auto &left = *std::prev(right);
      if (right == keys.end()) {
        return left.value;
      }
      return glm::mix(left.value, right->value,
                      (time - left.time) / (right->time - left.time));
    };
    auto value = evaluate(colors);
    value.a = evaluate(alpha).a;
    return value;
  }
};
struct ColorCurve {
  int mode;
  glm::vec4 minimum, maximum;
  Gradient lower, upper;
  static ColorCurve read(const nlohmann::json &data) {
    const auto color = [](const auto &value) {
      return glm::vec4(value.at("r"), value.at("g"), value.at("b"),
                       value.at("a"));
    };
    return {data.at("minMaxState"), color(data.at("minColor")),
            color(data.at("maxColor")), Gradient::read(data.at("minGradient")),
            Gradient::read(data.at("maxGradient"))};
  }
  glm::vec4 sample(float time, float random) const {
    switch (mode) {
    case 1:
      return upper.sample(time);
    case 2:
      return glm::mix(minimum, maximum, random);
    case 3:
      return glm::mix(lower.sample(time), upper.sample(time), random);
    case 4:
      return upper.sample(random);
    default:
      return maximum;
    }
  }
};
glm::vec3 vector(const nlohmann::json &data) {
  return {data.at("x"), data.at("y"), data.at("z")};
}
glm::quat rotation(glm::vec3 euler) {
  euler = glm::radians(euler);
  return glm::angleAxis(euler.y, glm::vec3(0, 1, 0)) *
         glm::angleAxis(euler.x, glm::vec3(1, 0, 0)) *
         glm::angleAxis(euler.z, glm::vec3(0, 0, 1));
}
BgaCurve curve(const nlohmann::json &data) {
  BgaCurve result;
  for (const auto &entry : data) {
    BgaKey key{entry.at(0), entry.at(1)};
    if (entry.size() > 2 && entry.at(2).is_string()) {
      key.interpolation = BgaInterpolation::Step;
      key.incoming = entry.size() == 4 ? entry.at(3).get<float>() : 0;
    } else if (entry.size() == 4) {
      key.interpolation = BgaInterpolation::Hermite;
      key.incoming = entry.at(2);
      key.outgoing = entry.at(3);
    }
    result.keys.push_back(key);
  }
  return result;
}
} // namespace

struct BgaParticles::Data {
  struct Birth {
    double time, stop;
  };
  struct Cached {
    std::size_t index = static_cast<std::size_t>(-1);
    float life = 0, size = 0, random = 0;
    glm::vec4 color{1};
    std::vector<glm::vec4> path;
  };
  std::vector<Birth> births;
  ParticleCurve life, speed, size, initialRotation, spin, sizeOverLife, gravity;
  std::array<ParticleCurve, 3> velocity, force, limit;
  ParticleCurve magnitude, rotationBySpeed;
  ColorCurve initialColor, color;
  glm::vec3 shapeSize, shapePosition;
  glm::quat shapeRotation;
  int shape, scaling;
  bool local, hasShape, hasVelocity, worldVelocity, hasForce, worldForce,
      hasLimit, separateLimit, hasSize, hasColor, hasSpin, hasRotationBySpeed;
  float coneAngle, radius, length, thickness, dampen, simulationSpeed, barRate,
      duration, maxLife;
  std::uint32_t seed;
  std::unordered_map<std::string, BgaCurve> tracks;
  mutable std::vector<Cached> cache;
  std::vector<glm::vec3> vertices;
  std::vector<Point> uv;
  std::vector<int> indices;
  bool chartClock = false;
  float minimumSize = 0, maximumSize = 1080;

  explicit Data(const nlohmann::json &data)
      : initialColor(
            ColorCurve::read(data.at("InitialModule").at("startColor"))),
        color(ColorCurve::read(data.at("ColorModule").at("gradient"))) {
    const auto &initial = data.at("InitialModule");
    const auto &shapeData = data.at("ShapeModule");
    life = ParticleCurve::read(initial.at("startLifetime"));
    speed = ParticleCurve::read(initial.at("startSpeed"));
    size = ParticleCurve::read(initial.at("startSize"));
    initialRotation = ParticleCurve::read(initial.at("startRotation"));
    gravity = ParticleCurve::read(initial.at("gravityModifier"));
    spin = ParticleCurve::read(data.at("RotationModule").at("curve"));
    rotationBySpeed =
        ParticleCurve::read(data.at("RotationBySpeedModule").at("curve"));
    sizeOverLife = ParticleCurve::read(data.at("SizeModule").at("curve"));
    hasSize = data.at("SizeModule").at("enabled");
    hasColor = data.at("ColorModule").at("enabled");
    hasSpin = data.at("RotationModule").at("enabled");
    hasRotationBySpeed = data.at("RotationBySpeedModule").at("enabled");
    const auto &v = data.at("VelocityModule");
    const auto &f = data.at("ForceModule");
    const auto &l = data.at("ClampVelocityModule");
    hasVelocity = v.at("enabled");
    worldVelocity = v.at("inWorldSpace");
    hasForce = f.at("enabled");
    worldForce = f.at("inWorldSpace");
    hasLimit = l.at("enabled");
    separateLimit = l.at("separateAxis");
    magnitude = ParticleCurve::read(l.at("magnitude"));
    dampen = l.at("dampen");
    int axis = 0;
    for (const auto *name : {"x", "y", "z"}) {
      velocity[axis] = ParticleCurve::read(v.at(name));
      force[axis] = ParticleCurve::read(f.at(name));
      limit[axis] = ParticleCurve::read(l.at(name));
      ++axis;
    }
    hasShape = shapeData.at("enabled");
    shape = shapeData.at("type");
    shapeSize = vector(shapeData.at("m_Scale"));
    shapePosition = vector(shapeData.at("m_Position"));
    shapeRotation = rotation(vector(shapeData.at("m_Rotation")));
    coneAngle = glm::radians(shapeData.at("angle").get<float>());
    radius = shapeData.at("radius").at("value");
    length = shapeData.at("length");
    thickness = shapeData.at("radiusThickness");
    local = data.at("moveWithTransform") == 1;
    scaling = data.at("scalingMode");
    simulationSpeed = data.at("simulationSpeed");
    duration = data.at("lengthInSec");
    maxLife = data.at("maxLife");
    barRate = data.at("barRate");
    seed = data.at("seed");
    if (!std::isfinite(simulationSpeed) || simulationSpeed <= 0 ||
        !std::isfinite(duration) || duration <= 0 || !std::isfinite(maxLife) ||
        maxLife <= 0) {
      throw std::invalid_argument("Invalid BGA particle timing");
    }
    chartClock = data.value("clock", "seconds") == "bars";
    if (data.contains("billboardSize")) {
      minimumSize = data.at("billboardSize").at(0);
      maximumSize = data.at("billboardSize").at(1);
    }
    if (data.contains("mesh")) {
      for (const auto &vertex : data.at("mesh").at("vertices")) {
        vertices.emplace_back(vertex.at(0).get<float>(),
                              vertex.at(1).get<float>(),
                              vertex.at(2).get<float>());
      }
      for (const auto &value : data.at("mesh").at("uv")) {
        uv.push_back({value.at(0), value.at(1)});
      }
      indices = data.at("mesh").at("triangles").get<std::vector<int>>();
    }
    for (const auto &birth : data.at("births")) {
      births.push_back({birth.at(0), birth.at(1)});
    }
    for (const auto &[name, keys] : data.at("tracks").items()) {
      tracks.emplace(name, curve(keys));
    }
    // The export schedule may be long; trajectories are bounded by the
    // authored maximum live particle count and rebuilt on arbitrary seeking.
    std::size_t capacity = 1, first = 0;
    for (std::size_t i = 0; i < births.size(); ++i) {
      while (first < i &&
             births[first].time < births[i].time - maxLife / simulationSpeed) {
        ++first;
      }
      capacity = std::max(capacity, i - first + 1);
    }
    cache.resize(
        std::min(capacity, static_cast<std::size_t>(std::max(
                               1, initial.at("maxNumParticles").get<int>()))));
  }
  float parameter(const char *name, float fallback, double birth) const {
    const auto found = tracks.find(name);
    return found == tracks.end() ? fallback
                                 : found->second.sample(birth * barRate);
  }
  const Cached &particle(std::size_t index, const glm::mat4 &matrix) const {
    auto &result = cache[index % cache.size()];
    if (result.index == index) {
      return result;
    }
    result.index = index;
    std::mt19937 random(seed + static_cast<std::uint32_t>(index) * 7919u);
    std::uniform_real_distribution<float> unit(0, 1);
    std::array<float, 16> r;
    for (auto &value : r) {
      value = unit(random);
    }
    const auto birth = births[index].time;
    const float phase =
        std::fmod(std::max(0.0, birth * simulationSpeed), duration) / duration;
    auto lifetime = life;
    lifetime.scalar =
        parameter("InitialModule.startLifetime.scalar", lifetime.scalar, birth);
    result.life = lifetime.sample(phase, r[0]);
    result.size = size.sample(phase, r[1]);
    result.random = r[2];
    result.color = initialColor.sample(phase, r[3]);
    result.path.clear();
    if (result.life <= 0) {
      return result;
    }
    glm::vec3 p(0), direction(0, 0, 1);
    if (hasShape && shape == 5) {
      p = glm::vec3(r[4] - .5f, r[5] - .5f, r[6] - .5f);
    } else if (hasShape && shape == 4) {
      const float angle = r[4] * 2 * std::numbers::pi_v<float>;
      const float radial =
          std::sqrt(std::lerp((1 - thickness) * (1 - thickness), 1.f, r[5]));
      // Cone (4) emits from its base disk. ConeVolume (8), used by
      // Stardust's separate profile, also samples along the cone length.
      p = {std::cos(angle) * radial * radius, std::sin(angle) * radial * radius,
           0};
      direction = glm::normalize(glm::vec3(
          std::cos(angle) * radial * std::sin(coneAngle),
          std::sin(angle) * radial * std::sin(coneAngle), std::cos(coneAngle)));
    }
    p = shapePosition + shapeRotation * (p * shapeSize);
    direction = shapeRotation * direction;
    glm::mat3 basis(matrix);
    const glm::vec3 scale(glm::length(basis[0]), glm::length(basis[1]),
                          glm::length(basis[2]));
    for (int axis = 0; axis < 3; ++axis) {
      basis[axis] /= scale[axis] > 0 ? scale[axis] : 1;
    }
    glm::vec3 v = direction * speed.sample(phase, r[7]);
    if (!local) {
      p = glm::vec3(matrix * glm::vec4(p, 1));
      v = basis * (scaling == 2 ? v : v * scale);
    } else if (scaling == 2) {
      p *= scale;
    }
    float angle = initialRotation.sample(phase, r[9]);
    result.path.push_back(glm::vec4(p, angle));
    const auto count = static_cast<std::size_t>(std::ceil(result.life * 60));
    result.path.reserve(count + 1);
    for (std::size_t frame = 1; frame <= count; ++frame) {
      const float dt = std::min(1.f / 60, result.life - (frame - 1) / 60.f);
      const float t = std::min(1.f, frame / 60.f / result.life);
      const double systemTime = birth + (frame / 60.0) / simulationSpeed;
      const float g = -9.81f * parameter("InitialModule.gravityModifier.scalar",
                                         gravity.sample(t, r[8]), systemTime);
      glm::vec3 added(0), acceleration(0, g, 0);
      if (hasVelocity) {
        for (int axis = 0; axis < 3; ++axis) {
          added[axis] = velocity[axis].sample(t, r[10 + axis]);
        }
        if (!local && !worldVelocity) {
          added = basis * added;
        } else if (local && worldVelocity) {
          added = glm::transpose(basis) * added;
        }
      }
      if (hasForce) {
        glm::vec3 forceValue;
        for (int axis = 0; axis < 3; ++axis) {
          forceValue[axis] = force[axis].sample(t, r[13 + axis]);
        }
        if (!local && !worldForce) {
          forceValue = basis * forceValue;
        } else if (local && worldForce) {
          forceValue = glm::transpose(basis) * forceValue;
        }
        acceleration += forceValue;
      }
      v += acceleration * dt;
      if (hasLimit) {
        const float damping = 1 - std::pow(1 - dampen, dt * 60);
        if (separateLimit) {
          auto total = glm::transpose(basis) * (v + added);
          for (int axis = 0; axis < 3; ++axis) {
            const float bound = std::abs(limit[axis].sample(t, r[2]));
            total[axis] = std::lerp(
                total[axis], std::clamp(total[axis], -bound, bound), damping);
          }
          v = basis * total - added;
        } else {
          const float speed = glm::length(v + added);
          const float bound = magnitude.sample(t, r[2]);
          if (speed > bound) {
            v = (v + added) * std::lerp(1.f, bound / speed, damping) - added;
          }
        }
      }
      p += (v + added) * dt;
      if (hasSpin) {
        angle += spin.sample(t, r[9]) * dt;
      }
      if (hasRotationBySpeed) {
        angle += rotationBySpeed.sample(glm::length(v + added), r[9]) * dt;
      }
      result.path.push_back(glm::vec4(p, angle));
    }
    return result;
  }
};

BgaParticles::BgaParticles(const nlohmann::json &data)
    : data_(std::make_unique<Data>(data)) {}
BgaParticles::~BgaParticles() = default;
bool BgaParticles::chartClock() const { return data_->chartClock; }
void BgaParticles::draw(Renderer &renderer, const Texture &texture,
                        SDL_FColor tint, double seconds,
                        const glm::mat4 &current,
                        const std::function<glm::mat4(double)> &atBirth) const {
  const auto &data = *data_;
  const auto first = std::ranges::lower_bound(
      data.births, seconds - data.maxLife / data.simulationSpeed, {},
      &Data::Birth::time);
  const auto last =
      std::ranges::upper_bound(data.births, seconds, {}, &Data::Birth::time);
  for (auto birth = first; birth != last; ++birth) {
    if (seconds >= birth->stop) {
      continue;
    }
    const auto index = static_cast<std::size_t>(birth - data.births.begin());
    const auto &slot = data.cache[index % data.cache.size()];
    const auto &particle = data.particle(
        index, slot.index == index ? glm::mat4(1) : atBirth(birth->time));
    const float age =
        static_cast<float>((seconds - birth->time) * data.simulationSpeed);
    if (age < 0 || age >= particle.life || particle.path.empty()) {
      continue;
    }
    const float frame = age * 60;
    const auto left =
        std::min(static_cast<std::size_t>(frame), particle.path.size() - 1);
    auto state =
        glm::mix(particle.path[left],
                 particle.path[std::min(left + 1, particle.path.size() - 1)],
                 frame - std::floor(frame));
    auto position = glm::vec3(state);
    if (data.local) {
      if (data.scaling == 2) {
        auto basis = glm::mat3(current);
        for (int axis = 0; axis < 3; ++axis) {
          const float scale = glm::length(basis[axis]);
          basis[axis] /= scale > 0 ? scale : 1;
        }
        position = glm::vec3(current[3]) + basis * position;
      } else {
        position = glm::vec3(current * glm::vec4(position, 1));
      }
    }
    const float progress = age / particle.life;
    const auto color =
        particle.color * (data.hasColor
                              ? data.color.sample(progress, particle.random)
                              : glm::vec4(1));
    float size =
        particle.size *
        (data.hasSize ? data.sizeOverLife.sample(progress, particle.random)
                      : 1);
    if (data.scaling != 2) {
      size *= glm::length(glm::vec3(current[0]));
    }
    SDL_FColor particleColor{color.r * tint.r, color.g * tint.g,
                             color.b * tint.b, color.a * tint.a};
    SDL_BlendMode blend;
    SDL_GetTextureBlendMode(texture.tex, &blend);
    if (blend == SDL_BLENDMODE_MUL) {
      particleColor.r *= particleColor.a;
      particleColor.g *= particleColor.a;
      particleColor.b *= particleColor.a;
    }
    if (!data.vertices.empty()) {
      auto basis = glm::mat3(current);
      for (int axis = 0; axis < 3; ++axis) {
        const float scale = glm::length(basis[axis]);
        basis[axis] /= scale > 0 ? scale : 1;
      }
      const auto spin = glm::angleAxis(state.w, glm::vec3(0, 0, 1));
      std::vector<Point> positions;
      positions.reserve(data.vertices.size());
      for (const auto &vertex : data.vertices) {
        const auto point = position + basis * (spin * (vertex * size));
        positions.push_back({point.x, point.y});
      }
      renderer.drawWorldGeometry(texture, positions, data.uv, data.indices,
                                 particleColor);
    } else {
      size = std::clamp(size, data.minimumSize, data.maximumSize);
      renderer.drawWorldTexture(texture, {position.x, position.y}, {size, size},
                                {.5f, .5f}, glm::degrees(state.w),
                                particleColor);
    }
  }
}
} // namespace dnx
