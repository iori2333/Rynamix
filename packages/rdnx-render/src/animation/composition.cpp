#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include <dnx/render/composition.h>

namespace dnx::render {
namespace {
constexpr float degToRad = std::numbers::pi_v<float> / 180.f;

struct FastRng {
  std::uint32_t state;

  explicit FastRng(unsigned seed) : state(static_cast<std::uint32_t>(seed)) {}

  float nextUnit() {
    state += 0x9e3779b9u;
    std::uint32_t z = state;
    z = (z ^ (z >> 16)) * 0x85ebca6bu;
    z = (z ^ (z >> 13)) * 0xc2b2ae35u;
    z ^= z >> 16;
    return static_cast<float>(z >> 8) * (1.f / 16777216.f);
  }
};

std::array<float, 14> sampleRandom(unsigned seed) {
  FastRng rng(seed);
  std::array<float, 14> values;
  for (auto &value : values) {
    value = rng.nextUnit();
  }
  return values;
}

std::array<float, 3> rotateQuat(std::array<float, 3> p,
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

Point rotate2D(Point p, float degrees) {
  if (degrees == 0) {
    return p;
  }
  const float rad = degrees * degToRad;
  const float cs = std::cos(rad), sn = std::sin(rad);
  return {p.x * cs - p.y * sn, p.x * sn + p.y * cs};
}

bool containsRect(const Rect &r, float x, float y) {
  return x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h;
}

float maxParticleLifeIn(std::span<const AnimationComposition::Layer> layers) {
  float limit = 0;
  for (const auto &layer : layers) {
    if (layer.type == AnimationComposition::Layer::Type::Particles &&
        layer.particles) {
      limit = std::max(limit, layer.particles->maxLife);
    } else if (layer.type == AnimationComposition::Layer::Type::Group) {
      limit = std::max(limit, maxParticleLifeIn(layer.children));
    }
  }
  return limit;
}

float maxReleaseDurationIn(
    std::span<const AnimationComposition::Layer> layers) {
  float limit = 0;
  for (const auto &layer : layers) {
    if (layer.type == AnimationComposition::Layer::Type::Particles &&
        layer.particles) {
      limit = std::max(limit, layer.particles->releaseDuration);
    } else if (layer.type == AnimationComposition::Layer::Type::Group) {
      limit = std::max(limit, maxReleaseDurationIn(layer.children));
    }
  }
  return limit;
}

bool hasBurstIn(std::span<const AnimationComposition::Layer> layers,
                float widthFactor) {
  for (const auto &layer : layers) {
    if (layer.type == AnimationComposition::Layer::Type::Particles &&
        layer.particles && layer.particles->burstCount(widthFactor) > 0) {
      return true;
    }
    if (layer.type == AnimationComposition::Layer::Type::Group &&
        hasBurstIn(layer.children, widthFactor)) {
      return true;
    }
  }
  return false;
}
} // namespace

float AnimationComposition::ParticleEmitter::scaledAmount(
    float amount, float widthFactor) const {
  return std::clamp(scaleCountWithWidth ? amount * widthFactor : amount, 0.f,
                    static_cast<float>(maxParticles));
}

int AnimationComposition::ParticleEmitter::burstCount(float widthFactor) const {
  return static_cast<int>(scaledAmount(burst, widthFactor));
}

float AnimationComposition::ParticleEmitter::emissionRate(
    float widthFactor) const {
  return scaledAmount(rate, widthFactor);
}

void AnimationComposition::ParticleEmitter::append(
    std::vector<Sprite> &batch, float age, double clipTime, unsigned seed,
    Point emitterOrigin, Point worldScale, Point shapeScale,
    float layerRotationDeg, Color parentColor) const {
  const auto random = sampleRandom(seed);
  const float lifetime = life.sampleAt(0, clipTime, random[0]);

  if (!(age >= 0 && age < lifetime)) {
    return;
  }

  const float progress = age / lifetime;
  const float r = random[1];

  // Evaluate visibility before running motion integration.
  const Color c = color.sampleAt(progress, clipTime, r);
  const Color tColor = tint.sampleAt(0, clipTime, random[8]);
  const float a = std::clamp(alpha.sampleAt(progress, clipTime, r), 0.f, 1.f);
  const Color finalColor{
      c.r * tColor.r * parentColor.r, c.g * tColor.g * parentColor.g,
      c.b * tColor.b * parentColor.b, c.a * tColor.a * a * parentColor.a};

  if (!(finalColor.a > 0)) {
    return;
  }

  const float startSpeed = speed.sampleAt(0, clipTime, random[4]);
  const bool mirrorX = worldScale.x < 0;
  const Point absScale{std::abs(worldScale.x), std::abs(worldScale.y)};

  std::array<float, 3> v{};
  std::array<float, 3> p{};

  const auto applyRotation = [&](std::array<float, 3> vec) {
    if (quaternion) {
      return rotateQuat(vec, *quaternion);
    }
    if (layerRotationDeg != 0) {
      const auto rot = rotate2D({vec[0], vec[1]}, layerRotationDeg);
      return std::array{rot.x, rot.y, vec[2]};
    }
    return vec;
  };

  if (shape == Shape::Ring) {
    const float theta = random[3] * 2 * std::numbers::pi_v<float>;
    const float cosA = std::cos(theta), sinA = std::sin(theta);
    const float spawnRadius =
        std::lerp(ringRadius[0], ringRadius[1], random[5]);
    p = applyRotation({cosA * spawnRadius, sinA * spawnRadius, 0});
    if (outward) {
      v = applyRotation({cosA * startSpeed, sinA * startSpeed, 0});
    } else {
      const float dirDeg = std::lerp(direction[0], direction[1], random[2]);
      const float dirRad = dirDeg * degToRad;
      v = applyRotation(
          {std::cos(dirRad) * startSpeed, std::sin(dirRad) * startSpeed, 0});
    }
  } else {
    if (use3D) {
      std::array<float, 3> dir{0.f, 0.f, 1.f};
      if (shape != Shape::Box || randomDirection > 0.f) {
        const float theta = random[3] * 2 * std::numbers::pi_v<float>;
        const float z = random[2] * 2 - 1;
        const float radius = std::sqrt(std::max(0.f, 1 - z * z));
        const std::array<float, 3> sphere{radius * std::cos(theta),
                                          radius * std::sin(theta), z};
        if (shape != Shape::Box || randomDirection >= 1.f) {
          dir = sphere;
        } else {
          const float w = std::clamp(randomDirection, 0.f, 1.f);
          dir = {sphere[0] * w, sphere[1] * w, std::lerp(1.f, sphere[2], w)};
          const float len =
              std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
          if (len > 1e-6f) {
            dir = {dir[0] / len, dir[1] / len, dir[2] / len};
          } else {
            dir = {0.f, 0.f, 1.f};
          }
        }
      }
      v = applyRotation(
          {dir[0] * startSpeed, dir[1] * startSpeed, dir[2] * startSpeed});
    } else {
      const float dirDeg = std::lerp(direction[0], direction[1], random[3]);
      const float dirRad = dirDeg * degToRad;
      v = applyRotation(
          {std::cos(dirRad) * startSpeed, std::sin(dirRad) * startSpeed, 0});
    }

    if (shape == Shape::Box) {
      p = applyRotation({(random[5] - .5f) * shapeSize[0],
                         (random[6] - .5f) * shapeSize[1],
                         (random[7] - .5f) * shapeSize[2]});
    } else if (shape == Shape::Rect) {
      float rx = (random[5] - .5f) * shapeSize[0];
      float ry = (random[6] - .5f) * shapeSize[1];
      if (!exclude.empty()) {
        FastRng retryRng(seed ^ 0x9e3779b9u);
        for (int attempt = 0; attempt < 16; ++attempt) {
          const auto rotP = applyRotation({rx, ry, 0});
          const float wx =
              emitterOrigin.x + (mirrorX ? -rotP[0] : rotP[0]) * absScale.x;
          const float wy = emitterOrigin.y + rotP[1] * absScale.y;
          const bool blocked =
              std::ranges::any_of(exclude, [&](const Rect &zone) {
                return containsRect(zone, wx, wy);
              });
          if (!blocked) {
            break;
          }
          rx = (retryRng.nextUnit() - .5f) * shapeSize[0];
          ry = (retryRng.nextUnit() - .5f) * shapeSize[1];
        }
      }
      p = applyRotation({rx, ry, 0});
    }
  }

  if (mirrorX) {
    v[0] = -v[0];
  }

  const float signedShapeX = mirrorX ? -shapeScale.x : shapeScale.x;
  p[0] *= signedShapeX;
  p[1] *= shapeScale.y;

  // Integrate particle motion in emitter-local space (before worldScale).
  const bool applyDrag = hasLimit && drag > 0;
  const bool invariantVel = hasVelocity && velocity[0].isTimeInvariant() &&
                            velocity[1].isTimeInvariant() &&
                            velocity[2].isTimeInvariant();
  std::array<float, 3> fixedAdded{};
  if (invariantVel) {
    fixedAdded = {velocity[0].invariantValue(random[11]),
                  velocity[1].invariantValue(random[12]),
                  velocity[2].invariantValue(random[13])};
    if (!worldVelocity) {
      fixedAdded = applyRotation(fixedAdded);
      if (mirrorX) {
        fixedAdded[0] = -fixedAdded[0];
      }
    }
  }

  if (!applyDrag && (!hasVelocity || invariantVel)) {
    p[0] += (v[0] + fixedAdded[0]) * age;
    p[1] += (v[1] + fixedAdded[1]) * age + .5f * gravity * age * age;
    p[2] += (v[2] + fixedAdded[2]) * age;
  } else if (startSpeed != 0 || hasVelocity || applyDrag || gravity != 0) {
    const bool invariantSpeedBound =
        applyDrag && !separateLimit && speedLimit.isTimeInvariant();
    const float fixedSpeedBound =
        invariantSpeedBound ? std::max(0.f, speedLimit.invariantValue(r)) : 0.f;
    const bool invariantAxisBounds =
        applyDrag && separateLimit && axisLimit[0].isTimeInvariant() &&
        axisLimit[1].isTimeInvariant() && axisLimit[2].isTimeInvariant();
    const std::array<float, 3> fixedAxisBounds =
        invariantAxisBounds
            ? std::array{std::abs(axisLimit[0].invariantValue(r)),
                         std::abs(axisLimit[1].invariantValue(r)),
                         std::abs(axisLimit[2].invariantValue(r))}
            : std::array<float, 3>{};

    constexpr float fixedStep = 1.f / 60.f;
    const float invLifetime = 1.f / lifetime;
    float elapsed = 0;
    const double birthClipTime = clipTime - age;
    while (elapsed < age) {
      const float remaining = age - elapsed;
      const bool fullStep = remaining >= fixedStep;
      const float dt = fullStep ? fixedStep : remaining;
      const float t = (elapsed + dt) * invLifetime;
      const double stepClipTime = birthClipTime + elapsed + dt;
      std::array<float, 3> added{};

      if (hasVelocity) {
        if (invariantVel) {
          added = fixedAdded;
        } else {
          for (int axis = 0; axis < 3; ++axis) {
            added[axis] =
                velocity[axis].sampleAt(t, stepClipTime, random[11 + axis]);
          }
          if (!worldVelocity) {
            added = applyRotation(added);
            if (mirrorX) {
              added[0] = -added[0];
            }
          }
        }
      }

      if (gravity != 0) {
        v[1] += gravity * dt;
      }

      if (applyDrag) {
        const float factorScale =
            fullStep ? drag : (1.f - std::pow(1.f - drag, dt * 60.f));
        if (separateLimit) {
          for (int axis = 0; axis < 3; ++axis) {
            const float bound =
                invariantAxisBounds
                    ? fixedAxisBounds[axis]
                    : std::abs(axisLimit[axis].sampleAt(t, stepClipTime, r));
            const float total = v[axis] + added[axis];
            if (std::abs(total) > bound) {
              v[axis] += (std::copysign(bound, total) - total) * factorScale;
            }
          }
        } else {
          const float tx = v[0] + added[0];
          const float ty = v[1] + added[1];
          const float tz = v[2] + added[2];
          const float length = std::sqrt(tx * tx + ty * ty + tz * tz);
          const float bound =
              invariantSpeedBound
                  ? fixedSpeedBound
                  : std::max(0.f, speedLimit.sampleAt(t, stepClipTime, r));
          if (length > bound && length > 0) {
            const float factor = std::lerp(1.f, bound / length, factorScale);
            v[0] = tx * factor - added[0];
            v[1] = ty * factor - added[1];
            v[2] = tz * factor - added[2];
          }
        }
      }

      p[0] += (v[0] + added[0]) * dt;
      p[1] += (v[1] + added[1]) * dt;
      p[2] += (v[2] + added[2]) * dt;

      elapsed += dt;
    }
  }

  const float wx = emitterOrigin.x + p[0] * absScale.x;
  const float wy = emitterOrigin.y + p[1] * absScale.y;

  const float diameter = size.sampleAt(0, clipTime, r) *
                         sizeOverLife.sampleAt(progress, clipTime, r);
  const float rotDeg = angle.sampleAt(0, clipTime, random[9]) +
                       spin.sampleAt(progress, clipTime, random[10]) * age;

  batch.push_back({{wx, wy},
                   {diameter * absScale.x, diameter * absScale.y},
                   {.5f, .5f},
                   rotDeg,
                   finalColor});
}

double AnimationComposition::localTime(double elapsed) const {
  if (!std::isfinite(elapsed)) {
    return 0;
  }
  if (duration <= 0) {
    return std::max(0., elapsed);
  }
  if (!loop) {
    return std::clamp(elapsed, 0., duration);
  }
  const double time = std::fmod(elapsed, duration);
  return time < 0 ? time + duration : time;
}

float AnimationComposition::maxParticleLife() const {
  return maxParticleLifeIn(layers);
}

float AnimationComposition::maxReleaseDuration() const {
  return maxReleaseDurationIn(layers);
}

bool AnimationComposition::hasBurst(float widthFactor) const {
  return hasBurstIn(layers, widthFactor);
}

bool AnimationComposition::isFinished(double elapsed) const {
  return duration > 0 && !loop && elapsed >= duration;
}

void CompositionRenderer::beginBatch() { ++batchDepth_; }

void CompositionRenderer::endBatch(Canvas &canvas) {
  if (batchDepth_ <= 0) {
    return;
  }
  --batchDepth_;
  if (batchDepth_ == 0) {
    flushBatch(canvas);
  }
}

void CompositionRenderer::flushBatch(Canvas &canvas) {
  if (!sprites_.empty() && batchTexture_.valid()) {
    canvas.sprites(batchTexture_, sprites_, batchBlend_);
  }
  sprites_.clear();
  batchTexture_ = {};
}

void CompositionRenderer::prepareBatch(Canvas &canvas,
                                       const TextureView &texture,
                                       BlendMode blend) {
  if (!sprites_.empty() && (batchTexture_ != texture || batchBlend_ != blend)) {
    flushBatch(canvas);
  }
  batchTexture_ = texture;
  batchBlend_ = blend;
}

void CompositionRenderer::draw(Canvas &canvas, const AnimationComposition &comp,
                               double elapsed, float opacity) {
  draw(canvas, comp, AnimationContext::at(elapsed).withOpacity(opacity));
}

void CompositionRenderer::draw(Canvas &canvas, const AnimationComposition &comp,
                               const AnimationContext &ctx) {
  if (comp.isFinished(ctx.elapsed)) {
    return;
  }
  const double time = comp.localTime(ctx.elapsed);
  const float globalOpacity =
      std::clamp(ctx.opacity, 0.f, 1.f) *
      std::clamp(comp.opacity.sampleAt(time, ctx.elapsed), 0.f, 1.f);
  if (!(globalOpacity > 0)) {
    return;
  }

  const TransformState root{
      .origin = ctx.origin,
      .scale = ctx.scale,
      .rotation = ctx.rotation,
      .color = {1, 1, 1, globalOpacity},
  };
  drawLayers(canvas, comp, comp.layers, root, time, ctx.elapsed, ctx);
}

void CompositionRenderer::drawLayers(
    Canvas &canvas, const AnimationComposition &comp,
    std::span<const AnimationComposition::Layer> layers,
    const TransformState &parent, double time, double clipTime,
    const AnimationContext &ctx) {
  using Type = AnimationComposition::Layer::Type;

  for (const auto &layer : layers) {
    if (layer.type != Type::Group && !ctx.channel.empty() &&
        layer.channel != ctx.channel) {
      continue;
    }

    double localT = time;
    if (layer.timeWindow) {
      const auto [start, end] = *layer.timeWindow;
      if (time < start || time >= end) {
        continue;
      }
      localT = time - start;
    }

    const Color layerTint = layer.color.sampleAt(localT, clipTime);
    const float layerAlpha =
        std::clamp(layer.opacity.sampleAt(localT, clipTime), 0.f, 1.f);
    const Color worldColor{parent.color.r * layerTint.r,
                           parent.color.g * layerTint.g,
                           parent.color.b * layerTint.b,
                           parent.color.a * layerTint.a * layerAlpha};
    if (!(worldColor.a > 0)) {
      continue;
    }

    const Point localPos{layer.x.sampleAt(localT, clipTime),
                         layer.y.sampleAt(localT, clipTime)};
    const Point localScale{layer.scaleX.sampleAt(localT, clipTime),
                           layer.scaleY.sampleAt(localT, clipTime)};
    const float localRot = layer.rotation.sampleAt(localT, clipTime);

    if (layer.type == Type::Particles) {
      drawParticles(canvas, comp, layer,
                    {parent.origin, parent.scale, parent.rotation, worldColor},
                    localT, clipTime, ctx);
      continue;
    }

    const Point scaledPos{localPos.x * parent.scale.x,
                          localPos.y * parent.scale.y};
    const Point rotatedPos = rotate2D(scaledPos, parent.rotation);
    const Point worldPos{parent.origin.x + rotatedPos.x,
                         parent.origin.y + rotatedPos.y};
    const Point worldScale{parent.scale.x * localScale.x,
                           parent.scale.y * localScale.y};
    const float handed = (parent.scale.x * parent.scale.y) < 0 ? -1.f : 1.f;
    const float worldRot = parent.rotation + localRot * handed;

    if (layer.type == Type::Group) {
      drawLayers(canvas, comp, layer.children,
                 {worldPos, worldScale, worldRot, worldColor}, localT, clipTime,
                 ctx);
      continue;
    }

    if (layer.type == Type::Fill) {
      if (batchDepth_ > 0) {
        flushBatch(canvas);
      }
      if (layer.size.x <= 0 || layer.size.y <= 0) {
        const auto vp = canvas.viewport().logical;
        canvas.fillRect({0, 0, float(vp.width), float(vp.height)}, worldColor);
      } else {
        const float w = layer.size.x *
                        (layer.scaleWithWidth ? ctx.widthScale : 1.f) *
                        worldScale.x;
        const float h = layer.size.y * worldScale.y;
        const float x0 = -layer.pivot.x * w;
        const float y0 = -layer.pivot.y * h;
        const float x1 = x0 + w;
        const float y1 = y0 + h;
        const auto corner = [&](float lx, float ly) {
          const auto rp = rotate2D({lx, ly}, worldRot);
          return Vertex{{worldPos.x + rp.x, worldPos.y + rp.y}, worldColor, {}};
        };
        const std::array verts{corner(x0, y0), corner(x1, y0), corner(x1, y1),
                               corner(x0, y1)};
        constexpr std::array<int, 6> indices{0, 1, 2, 0, 2, 3};
        canvas.triangles(verts, indices);
      }
      continue;
    }

    if (layer.type == Type::Sprite || layer.type == Type::Sequence) {
      TextureView tex = layer.texture;
      if (layer.type == Type::Sequence) {
        if (layer.frames.empty()) {
          continue;
        }
        std::size_t idx = 0;
        if (layer.fps > 0) {
          const double raw = std::floor(localT * layer.fps);
          const auto n = static_cast<std::int64_t>(layer.frames.size());
          auto i = static_cast<std::int64_t>(raw);
          if (comp.loop) {
            i = ((i % n) + n) % n;
          } else {
            i = std::clamp<std::int64_t>(i, 0, n - 1);
          }
          idx = static_cast<std::size_t>(i);
        } else {
          const float sampled = layer.frame.sampleAt(localT, clipTime);
          if (std::isfinite(sampled)) {
            idx = static_cast<std::size_t>(std::clamp(
                sampled, 0.f, static_cast<float>(layer.frames.size() - 1)));
          }
        }
        tex = layer.frames[idx];
      }
      if (!tex.valid()) {
        continue;
      }
      Point baseSize = layer.size.x > 0 && layer.size.y > 0
                           ? layer.size
                           : Point{float(tex.w), float(tex.h)};
      if (layer.scaleWithWidth) {
        baseSize.x *= ctx.widthScale;
      }
      const Sprite sprite{
          worldPos,
          {baseSize.x * worldScale.x, baseSize.y * worldScale.y},
          layer.pivot,
          worldRot,
          worldColor};
      if (batchDepth_ > 0) {
        prepareBatch(canvas, tex, layer.blend);
        sprites_.push_back(sprite);
      } else {
        canvas.sprite(tex, sprite, layer.blend);
      }
      continue;
    }

    if (layer.type == Type::Mesh) {
      if (batchDepth_ > 0) {
        flushBatch(canvas);
      }
      if (!layer.texture.valid() || !layer.mesh ||
          *layer.mesh >= comp.meshes.size()) {
        continue;
      }
      const auto &mesh = comp.meshes[*layer.mesh];
      if (!mesh.frames || mesh.uv.empty() ||
          mesh.frames > mesh.vertices.size() / mesh.uv.size()) {
        continue;
      }
      const float sample = layer.frame.sampleAt(localT, clipTime);
      if (!std::isfinite(sample)) {
        continue;
      }
      const float frame =
          std::clamp(sample, 0.f, static_cast<float>(mesh.frames - 1));
      const auto first = static_cast<std::size_t>(frame);
      const auto second = std::min(first + 1, mesh.frames - 1);
      const float fraction = frame - static_cast<float>(first);
      const float angle = worldRot * degToRad;
      const float cs = std::cos(angle), sn = std::sin(angle);
      vertices_.resize(mesh.uv.size());

      for (std::size_t i = 0; i < vertices_.size(); ++i) {
        const auto a = mesh.vertices[first * vertices_.size() + i];
        const auto b = mesh.vertices[second * vertices_.size() + i];
        const float x = std::lerp(a.x, b.x, fraction) * worldScale.x;
        const float y = std::lerp(a.y, b.y, fraction) * worldScale.y;
        vertices_[i] = {
            {worldPos.x + x * cs - y * sn, worldPos.y + x * sn + y * cs},
            worldColor,
            {mesh.uv[i].x, mesh.uv[i].y}};
      }
      canvas.mesh(layer.texture, vertices_, mesh.indices, layer.blend);
    }
  }
}

void CompositionRenderer::drawParticles(
    Canvas &canvas, const AnimationComposition &comp,
    const AnimationComposition::Layer &layer, const TransformState &parent,
    double time, double clipTime, const AnimationContext &ctx) {
  if (ctx.particleStep <= 0 || !layer.particles) {
    return;
  }
  const auto &em = *layer.particles;
  if (!em.texture.valid()) {
    return;
  }

  const Point localPos{layer.x.sampleAt(time, clipTime),
                       layer.y.sampleAt(time, clipTime)};
  const Point localScale{layer.scaleX.sampleAt(time, clipTime),
                         layer.scaleY.sampleAt(time, clipTime)};
  const float localRot = layer.rotation.sampleAt(time, clipTime);

  const float absScaleX = std::abs(parent.scale.x) * std::abs(localScale.x);
  const float absScaleY = std::abs(parent.scale.y) * std::abs(localScale.y);
  if (!(absScaleX > 0 && absScaleY > 0)) {
    return;
  }

  const bool mirrorX = parent.scale.x < 0;
  const Point effectiveScale{mirrorX ? -absScaleX : absScaleX, absScaleY};

  // Compute emitter shape scale (note-width-scaled spawn spread when
  // requested).
  Point shapeScale = ctx.shapeScale;
  if (em.scaleShapeWithWidth && em.referenceWidth > 0 &&
      ctx.shapeScale.x == 1.f && ctx.shapeScale.y == 1.f) {
    shapeScale.x = ctx.widthScale;
  }

  // Emitter origin: parent.origin + mirrored offset*absParentScale +
  // (localPos * shapeScale) * absParentScale.
  const float offX = mirrorX ? -em.offset.x : em.offset.x;
  const float posX =
      mirrorX ? -localPos.x * shapeScale.x : localPos.x * shapeScale.x;
  const Point emitterOrigin{
      parent.origin.x + (offX + posX) * std::abs(parent.scale.x),
      parent.origin.y +
          (em.offset.y + localPos.y * shapeScale.y) * std::abs(parent.scale.y)};
  const float emitterRot = parent.rotation + localRot;
  const unsigned baseSeed = ctx.seedBase + em.seedOffset;

  if (batchDepth_ > 0) {
    prepareBatch(canvas, em.texture, layer.blend);
  } else {
    sprites_.clear();
  }

  // 1) Beat-triggered bursts (e.g. startup rhythmic sparks)
  if (em.onBeat > 0 && em.burst > 0) {
    const int count = em.burstCount(ctx.widthFactor);
    if (count > 0) {
      const double t = comp.duration > 0 && comp.loop ? clipTime : time;
      const auto lastBeat = static_cast<std::int64_t>(
          std::floor((t - em.beatOffset) / em.onBeat));
      const auto rawFirst = static_cast<std::int64_t>(
          std::floor((t - em.maxLife - em.beatOffset) / em.onBeat));
      const auto firstBeat =
          em.prewarm ? rawFirst : std::max<std::int64_t>(0, rawFirst);
      for (auto beat = firstBeat; beat <= lastBeat; ++beat) {
        const double beatTime = beat * em.onBeat + em.beatOffset;
        const float age = static_cast<float>(t - beatTime);
        if (age < 0 || age >= em.maxLife) {
          continue;
        }
        const unsigned beatSeed =
            baseSeed + static_cast<unsigned>(beat) * 7919u;
        for (int i = 0; i < count; i += ctx.particleStep) {
          em.append(sprites_, age, t, beatSeed + static_cast<unsigned>(i),
                    emitterOrigin, effectiveScale, shapeScale, emitterRot,
                    parent.color);
        }
      }
    }
  } else if (em.burst > 0) {
    // 2) One-shot burst at t = 0
    const int count = em.burstCount(ctx.widthFactor);
    const float age = static_cast<float>(time);
    if (count > 0 && age >= 0 && age < em.maxLife) {
      for (int i = 0; i < count; i += ctx.particleStep) {
        em.append(sprites_, age, clipTime, baseSeed + static_cast<unsigned>(i),
                  emitterOrigin, effectiveScale, shapeScale, emitterRot,
                  parent.color);
      }
    }
  }

  // 3) Continuous rate emission
  if (em.rate > 0) {
    const float emission = em.emissionRate(ctx.widthFactor);
    if (emission > 0) {
      const double t = comp.duration > 0 && comp.loop ? clipTime : time;
      double emitLimit = t;
      if (ctx.emitEnd) {
        const double cutoff = std::max(0.0, *ctx.emitEnd + em.releaseDuration);
        if (ctx.stopAtRelease ? (t > cutoff) : (t > cutoff + em.maxLife)) {
          emitLimit = -1;
        } else {
          emitLimit = std::min(t, cutoff);
        }
      }
      if (emitLimit >= 0) {
        const auto lastParticle =
            static_cast<std::int64_t>(std::floor(emitLimit * emission));
        const auto rawFirst =
            static_cast<std::int64_t>(std::floor((t - em.maxLife) * emission));
        const auto clampedFirst = std::max(
            rawFirst, lastParticle - AnimationComposition::maxParticles);
        const auto firstParticle =
            em.prewarm ? clampedFirst : std::max<std::int64_t>(0, clampedFirst);
        const auto step = ctx.particleStep;
        const auto rem = firstParticle % step;
        const auto aligned =
            rem == 0 ? firstParticle
                     : firstParticle + (rem > 0 ? step - rem : -rem);
        for (auto i = aligned; i <= lastParticle; i += step) {
          const float age =
              static_cast<float>(t - static_cast<double>(i) / emission);
          if (age < 0 || age >= em.maxLife) {
            continue;
          }
          em.append(sprites_, age, t, baseSeed + static_cast<unsigned>(i),
                    emitterOrigin, effectiveScale, shapeScale, emitterRot,
                    parent.color);
        }
      }
    }
  }

  if (batchDepth_ == 0 && !sprites_.empty()) {
    canvas.sprites(em.texture, sprites_, layer.blend);
  }
}

void CompositionRenderer::warm(Canvas &canvas, const AnimationComposition &comp,
                               const AnimationContext &ctx) {
  if (ctx.particleStep <= 0) {
    return;
  }
  if (batchDepth_ > 0) {
    flushBatch(canvas);
  }
  warmLayers(canvas, comp.layers, ctx);
}

void CompositionRenderer::warmLayers(
    Canvas &canvas, std::span<const AnimationComposition::Layer> layers,
    const AnimationContext &ctx) {
  using Type = AnimationComposition::Layer::Type;
  for (const auto &layer : layers) {
    if (layer.type == Type::Group) {
      warmLayers(canvas, layer.children, ctx);
      continue;
    }
    if (layer.type != Type::Particles || !layer.particles ||
        !layer.particles->texture.valid()) {
      continue;
    }
    const auto &em = *layer.particles;
    const int count = em.burstCount(ctx.widthFactor);
    sprites_.clear();
    const unsigned baseSeed = ctx.seedBase + em.seedOffset;
    for (int i = 0; i < count; i += ctx.particleStep) {
      em.append(sprites_, 0, 0, baseSeed + static_cast<unsigned>(i), {}, {1, 1},
                {1, 1}, 0, {1, 1, 1, 1});
    }
    for (auto &sprite : sprites_) {
      sprite = {.origin = {0, 0}, .size = {1, 1}, .tint = {0, 0, 0, 0}};
    }
    canvas.sprites(em.texture, sprites_, layer.blend);
  }
  sprites_.clear();
}
} // namespace dnx::render
