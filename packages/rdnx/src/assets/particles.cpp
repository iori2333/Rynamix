#include <algorithm>

#include <dnx/animation_reader.h>
#include <dnx/particles.h>
#include <dnx/theme.h>
#include "assets/animation_values.h"

namespace dnx {
namespace {
void readTransform(render::ParticleProfile &p, const nlohmann::json &data) {
  data.at("position").get_to(p.position);
  data.at("rotation").get_to(p.quaternion);
  const auto offset =
      data.contains("offset") ? animation::point(data.at("offset")) : Point{};
  p.offset = {offset.x, offset.y};
}

void readEmission(render::ParticleProfile &p, const nlohmann::json &data,
                  ParticleMode mode) {
  p.scaleWithWidth = data.value("scaleWithWidth", p.scaleWithWidth);
  if (mode == ParticleMode::Burst) {
    p.burst = data.value("burst", p.burst);
    if (data.contains("referenceWidth")) {
      p.referenceWidth = animation::number(data.at("referenceWidth"), 1);
    }
  } else {
    p.emission = data.value("emission", p.emission);
    p.releaseDuration = data.value("releaseDuration", p.releaseDuration);
  }
  if (!(p.burst >= 0 && p.burst <= render::ParticleProfile::maxParticles &&
        p.emission >= 0 &&
        p.emission <= render::ParticleProfile::maxParticles &&
        p.releaseDuration >= 0 && p.releaseDuration <= 30)) {
    throw std::invalid_argument("invalid particle emission");
  }
}

} // namespace
void readParticleVariant(render::ParticleProfile &p, const nlohmann::json &data,
                         ParticleMode mode) {
  readTransform(p, data);
  readEmission(p, data, mode);
}

render::ParticleProfile
readParticleProfile(const nlohmann::json &data, ParticleMode mode,
                    const render::ParticleProfile *colorFallback) {
  render::ParticleProfile p;
  const auto clip = readAnimationClip(data);

  if (clip.duration() != 1 || clip.loops()) {
    throw std::invalid_argument("particle tracks use normalized lifetime");
  }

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

  for (std::size_t i = 0; i < 4; ++i) {
    p.colorTracks[i] = clip.track(std::string("color.") + "rgba"[i]);
  }

  const auto color = [](const auto &rgba) -> render::Color {
    return {rgba.at(0), rgba.at(1), rgba.at(2), rgba.at(3)};
  };
  if (data.contains("startColor")) {
    p.startColor = color(data.at("startColor"));
    p.randomStartColor = data.contains("startColorMinimum");
    p.startColorMinimum =
        p.randomStartColor ? color(data.at("startColorMinimum")) : p.startColor;
  } else if (colorFallback) {
    p.startColor = colorFallback->startColor;
    p.randomStartColor = colorFallback->randomStartColor;
    p.startColorMinimum = colorFallback->startColorMinimum;
  } else {
    throw std::invalid_argument("missing particle startColor");
  }

  p.hasVelocity = data.at("velocityEnabled");
  p.worldVelocity = data.at("worldVelocity");
  p.hasLimit = data.at("limitEnabled");
  p.separateLimit = data.at("separateLimit");
  p.dampen = data.at("dampen");
  data.at("shape").get_to(p.shape);
  if (const auto radius = data.find("emitRadius"); radius != data.end()) {
    const auto pair = animation::point(*radius);
    if (!(pair.x >= 0 && pair.y >= pair.x && pair.y <= 65536)) {
      throw std::invalid_argument("invalid particle emitRadius");
    }
    p.emitRadius = {pair.x, pair.y};
  }
  readTransform(p, data.at("transform"));

  if (!data.contains(mode == ParticleMode::Burst ? "burst" : "emission")) {
    throw std::invalid_argument("missing particle emission");
  }

  readEmission(p, data, mode);

  if (!(p.maxLife > 0 && p.maxLife <= 30)) {
    throw std::invalid_argument("invalid particle profile");
  }

  return p;
}

ParticleAsset readParticles(const AnimationAssets &assets, ParticleMode mode) {
  ParticleAsset asset;
  asset.texture = *assets.textures.at("particle");
  asset.profile = readParticleProfile(assets.definition, mode);
  return asset;
}

} // namespace dnx
