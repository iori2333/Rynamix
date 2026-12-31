#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>

#include <dnx/animation_asset.h>
#include <dnx/animation_reader.h>
#include <dnx/theme.h>
#include "assets/animation_values.h"

namespace dnx {
namespace {
using Json = nlohmann::json;

void require(bool valid,
             const char *message = "invalid animation composition") {
  if (!valid) {
    throw std::invalid_argument(message);
  }
}

unsigned hashLayerName(std::string_view name) {
  unsigned h = 2166136261u;
  for (unsigned char c : name) {
    h ^= c;
    h *= 16777619u;
  }
  return h;
}

std::vector<render::Point> readPoints(const ResourceId &file) {
  auto stream = resources().open(file);
  const auto bytes = stream.size();
  require(bytes > 0 && bytes <= 16 * 1024 * 1024 && bytes % 8 == 0,
          "invalid vertex buffer size");
  static_assert(sizeof(render::Point) == 8 && sizeof(float) == 4);
  std::vector<render::Point> result(bytes / sizeof(render::Point));
  stream.read(std::as_writable_bytes(std::span(result)));
  for (auto &p : result) {
    if constexpr (std::endian::native == std::endian::big) {
      const auto swap = [](float v) {
        return std::bit_cast<float>(
            std::byteswap(std::bit_cast<std::uint32_t>(v)));
      };
      p.x = swap(p.x);
      p.y = swap(p.y);
    }
    require(std::isfinite(p.x) && std::isfinite(p.y), "non-finite vertex");
  }
  return result;
}

Json resolvePreset(const Json &layer, const Json *presets, int depth = 0) {
  require(depth < 16, "cyclic or too deep preset inheritance");
  require(layer.is_object(), "layer must be an object");
  if (!layer.contains("extends")) {
    return layer;
  }
  require(presets != nullptr && presets->is_object(),
          "layer extends preset but no presets are defined");
  const auto name = layer.at("extends").get<std::string>();
  require(!name.empty() && presets->contains(name), "unknown preset");
  Json base = resolvePreset(presets->at(name), presets, depth + 1);
  Json patch = layer;
  patch.erase("extends");
  base.merge_patch(patch);
  return base;
}

struct ReadState {
  const AnimationAssets &assets;
  const Json *presets = nullptr;
  const std::map<std::string, std::size_t> &meshIds;
  std::vector<std::shared_ptr<const Texture>> &textures;
  TrackContext clipCtx;
  float referenceWidth = 0;

  render::TextureView texture(const std::string &key) {
    require(!key.empty(), "empty texture key");
    auto it = assets.textures.find(key);
    require(it != assets.textures.end() && it->second != nullptr,
            "unknown texture key");
    textures.push_back(it->second);
    return it->second->view();
  }

  render::AnimationComposition::ParticleEmitter
  readParticles(const Json &data, const std::string &id,
                const TrackContext &layerCtx) {
    using Emitter = render::AnimationComposition::ParticleEmitter;
    Emitter em;
    em.texture = texture(data.at("texture").get<std::string>());

    const TrackContext lifeCtx{.duration = 1.0, .bpm = layerCtx.bpm};
    const auto &emit = data.at("emit");
    require(emit.is_object(), "particles.emit must be an object");

    if (emit.contains("burst")) {
      em.burst = animation::number(
          emit.at("burst"), 0,
          static_cast<float>(render::AnimationComposition::maxParticles));
    }
    if (emit.contains("rate")) {
      em.rate = animation::number(
          emit.at("rate"), 0,
          static_cast<float>(render::AnimationComposition::maxParticles));
      if (emit.contains("per")) {
        const float per = animation::number(emit.at("per"), 1e-4f, 3600.f);
        em.rate /= per;
      }
    }
    if (emit.contains("onBeat")) {
      em.onBeat = readTimeValue(emit.at("onBeat"), layerCtx.bpm);
      require(em.onBeat > 0, "emit.onBeat must be positive");
    }
    if (emit.contains("beatOffset")) {
      em.beatOffset = readTimeValue(emit.at("beatOffset"), layerCtx.bpm);
    }
    if (emit.contains("release")) {
      em.releaseDuration = animation::number(emit.at("release"), 0, 30);
    }
    em.prewarm = emit.value("prewarm", false);
    em.scaleCountWithWidth = emit.value("scaleWithWidth", false);
    em.seedOffset = emit.contains("seed") ? emit.at("seed").get<unsigned>()
                                          : hashLayerName(id);
    em.referenceWidth = referenceWidth;

    if (data.contains("shape")) {
      const auto &shape = data.at("shape");
      require(shape.is_object(), "particles.shape must be an object");
      const auto type = shape.at("type").get<std::string>();
      if (type == "point") {
        em.shape = Emitter::Shape::Point;
      } else if (type == "box") {
        em.shape = Emitter::Shape::Box;
        const auto &sz = shape.at("size");
        require(sz.is_array() && (sz.size() == 2u || sz.size() == 3u),
                "box shape size requires 2 or 3 numbers");
        em.shapeSize[0] = animation::number(sz.at(0), 0);
        em.shapeSize[1] = animation::number(sz.at(1), 0);
        em.shapeSize[2] =
            sz.size() == 3u ? animation::number(sz.at(2), 0) : 0.f;
        if (em.shapeSize[2] > 0) {
          em.use3D = true;
        }
        em.scaleShapeWithWidth = shape.value("scaleWithWidth", false);
        if (shape.contains("referenceWidth")) {
          em.referenceWidth = animation::number(shape.at("referenceWidth"), 1);
        }
        if (shape.contains("randomDirection")) {
          em.randomDirection =
              animation::number(shape.at("randomDirection"), 0, 1);
        }
      } else if (type == "ring") {
        em.shape = Emitter::Shape::Ring;
        const auto r = animation::point(shape.at("radius"), 0);
        require(r.y >= r.x, "ring max radius must be >= min radius");
        em.ringRadius = {r.x, r.y};
        em.outward = shape.value("outward", true);
      } else if (type == "rect") {
        em.shape = Emitter::Shape::Rect;
        const auto sz = animation::point(shape.at("size"), 1e-3f);
        em.shapeSize = {sz.x, sz.y, 0};
        if (shape.contains("exclude")) {
          const auto &zones = shape.at("exclude");
          require(zones.is_array() && zones.size() <= 16u,
                  "invalid shape exclude list");
          for (const auto &z : zones) {
            require(z.is_array() && z.size() == 4u,
                    "exclude rect requires [x, y, w, h]");
            em.exclude.push_back(
                {animation::number(z.at(0)), animation::number(z.at(1)),
                 animation::number(z.at(2), 0), animation::number(z.at(3), 0)});
          }
        }
      } else {
        throw std::invalid_argument("unknown particle shape: " + type);
      }
    }

    if (data.contains("offset")) {
      em.offset = animation::point(data.at("offset"));
    }

    if (data.contains("life")) {
      em.life = readAnimationTrack(data.at("life"), lifeCtx);
    }
    em.maxLife = std::max(em.life.sample(0, 0), em.life.sample(0, 1));
    require(em.maxLife > 0 && em.maxLife <= 30, "invalid particle life");

    if (data.contains("speed")) {
      em.speed = readAnimationTrack(data.at("speed"), lifeCtx);
    }
    if (data.contains("direction")) {
      const auto dir = animation::point(data.at("direction"));
      em.direction = {dir.x, dir.y};
    }
    if (data.contains("rotate3d")) {
      const auto &q = data.at("rotate3d");
      require(q.is_array() && q.size() == 4u, "rotate3d requires 4 numbers");
      em.quaternion = {animation::number(q.at(0)), animation::number(q.at(1)),
                       animation::number(q.at(2)), animation::number(q.at(3))};
      em.use3D = true;
    }
    if (data.contains("size")) {
      em.size = readAnimationTrack(data.at("size"), lifeCtx);
    }
    if (data.contains("sizeOverLife")) {
      em.sizeOverLife = readAnimationTrack(data.at("sizeOverLife"), lifeCtx);
    }
    if (data.contains("angle")) {
      em.angle = readAnimationTrack(data.at("angle"), lifeCtx);
    }
    if (data.contains("spin")) {
      em.spin = readAnimationTrack(data.at("spin"), lifeCtx);
    }
    if (data.contains("tint")) {
      em.tint = readColorTrack(data.at("tint"), lifeCtx);
    }
    if (data.contains("color")) {
      em.color = readColorTrack(data.at("color"), lifeCtx);
    }
    if (data.contains("alpha")) {
      em.alpha = readAnimationTrack(data.at("alpha"), lifeCtx);
    }

    if (data.contains("velocity")) {
      const auto &vel = data.at("velocity");
      require(vel.is_array() && (vel.size() == 2u || vel.size() == 3u),
              "velocity requires 2 or 3 tracks");
      em.hasVelocity = true;
      em.velocity[0] = readAnimationTrack(vel.at(0), lifeCtx);
      em.velocity[1] = readAnimationTrack(vel.at(1), lifeCtx);
      em.velocity[2] = vel.size() == 3u ? readAnimationTrack(vel.at(2), lifeCtx)
                                        : render::AnimationTrack::constant(0);
      em.worldVelocity = data.value("worldVelocity", false);
    }

    if (data.contains("drag")) {
      em.drag = animation::number(data.at("drag"), 0, 1);
      if (em.drag > 0) {
        em.hasLimit = true;
      }
    }
    if (data.contains("gravity")) {
      em.gravity = animation::number(data.at("gravity"), -65536, 65536);
    }
    if (data.contains("speedLimit")) {
      const auto &lim = data.at("speedLimit");
      em.hasLimit = true;
      if (lim.is_array()) {
        require(lim.size() == 2u || lim.size() == 3u,
                "axis speedLimit requires 2 or 3 tracks");
        em.separateLimit = true;
        em.axisLimit[0] = readAnimationTrack(lim.at(0), lifeCtx);
        em.axisLimit[1] = readAnimationTrack(lim.at(1), lifeCtx);
        em.axisLimit[2] = lim.size() == 3u
                              ? readAnimationTrack(lim.at(2), lifeCtx)
                              : render::AnimationTrack::constant(0);
      } else {
        em.separateLimit = false;
        em.speedLimit = readAnimationTrack(lim, lifeCtx);
      }
      if (!data.contains("drag")) {
        em.drag = 1.f;
      }
    }

    return em;
  }

  std::vector<render::AnimationComposition::Layer>
  readLayerMap(const Json &mapData, int depth) {
    require(depth < 8, "layer group nesting too deep");
    require(mapData.is_object() && !mapData.empty() && mapData.size() <= 128u,
            "layers must be a non-empty object with at most 128 entries");
    std::vector<render::AnimationComposition::Layer> result;
    result.reserve(mapData.size());

    for (const auto &[name, rawLayer] : mapData.items()) {
      require(!name.empty(), "empty layer name");
      const Json layer = resolvePreset(rawLayer, presets);
      using Layer = render::AnimationComposition::Layer;
      Layer node;
      node.id = name;
      node.order = layer.value("order", 0);
      node.channel = layer.value("channel", std::string{});
      node.blend = animation::blend(layer);

      TrackContext layerCtx = clipCtx;
      if (layer.contains("time")) {
        const auto &win = layer.at("time");
        require(win.is_array() && win.size() == 2u,
                "layer time requires [start, end]");
        const double start = readTimeValue(win.at(0), clipCtx.bpm);
        const double end = readTimeValue(win.at(1), clipCtx.bpm);
        require(end > start, "layer time end must exceed start");
        node.timeWindow = {start, end};
        layerCtx.duration = end - start;
        layerCtx.unbounded = false;
      }

      if (layer.contains("pos")) {
        const auto &pos = layer.at("pos");
        require(pos.is_array() && pos.size() == 2u, "pos requires [x, y]");
        node.x = readAnimationTrack(pos.at(0), layerCtx);
        node.y = readAnimationTrack(pos.at(1), layerCtx);
      }
      if (layer.contains("scale")) {
        const auto &sc = layer.at("scale");
        if (sc.is_array()) {
          require(sc.size() == 2u, "scale array requires [scaleX, scaleY]");
          node.scaleX = readAnimationTrack(sc.at(0), layerCtx);
          node.scaleY = readAnimationTrack(sc.at(1), layerCtx);
        } else {
          node.scaleX = node.scaleY = readAnimationTrack(sc, layerCtx);
        }
      }
      if (layer.contains("rotate")) {
        node.rotation = readAnimationTrack(layer.at("rotate"), layerCtx);
      }
      if (layer.contains("opacity")) {
        node.opacity = readAnimationTrack(layer.at("opacity"), layerCtx);
      }

      const auto type = layer.at("type").get<std::string>();
      if (type != "particles" && layer.contains("color")) {
        node.color = readColorTrack(layer.at("color"), layerCtx);
      }

      if (type == "group") {
        node.type = Layer::Type::Group;
        node.children = readLayerMap(layer.at("layers"), depth + 1);
      } else if (type == "sprite") {
        node.type = Layer::Type::Sprite;
        node.texture = texture(layer.at("texture").get<std::string>());
        if (layer.contains("size")) {
          node.size = animation::point(layer.at("size"), 1e-3f);
        }
        if (layer.contains("pivot")) {
          node.pivot = animation::point(layer.at("pivot"));
        }
        node.scaleWithWidth = layer.value("scaleWithWidth", false);
      } else if (type == "sequence") {
        node.type = Layer::Type::Sequence;
        const auto &frames = layer.at("frames");
        require(frames.is_array() && !frames.empty() && frames.size() <= 256u,
                "sequence frames must be non-empty array");
        for (const auto &frameKey : frames) {
          node.frames.push_back(texture(frameKey.get<std::string>()));
        }
        if (layer.contains("fps")) {
          node.fps = animation::number(layer.at("fps"), 1e-3f, 240.f);
        } else if (layer.contains("frame")) {
          node.frame = readAnimationTrack(layer.at("frame"), layerCtx);
        }
        if (layer.contains("size")) {
          node.size = animation::point(layer.at("size"), 1e-3f);
        }
        if (layer.contains("pivot")) {
          node.pivot = animation::point(layer.at("pivot"));
        }
        node.scaleWithWidth = layer.value("scaleWithWidth", false);
      } else if (type == "fill") {
        node.type = Layer::Type::Fill;
        if (layer.contains("size")) {
          node.size = animation::point(layer.at("size"), 1e-3f);
        }
        if (layer.contains("pivot")) {
          node.pivot = animation::point(layer.at("pivot"));
        }
        node.scaleWithWidth = layer.value("scaleWithWidth", false);
      } else if (type == "mesh") {
        node.type = Layer::Type::Mesh;
        node.texture = texture(layer.at("texture").get<std::string>());
        const auto meshName = layer.at("mesh").get<std::string>();
        const auto it = meshIds.find(meshName);
        require(it != meshIds.end(), "unknown mesh geometry");
        node.mesh = it->second;
        if (layer.contains("frame")) {
          node.frame = readAnimationTrack(layer.at("frame"), layerCtx);
        }
      } else if (type == "particles") {
        node.type = Layer::Type::Particles;
        node.particles = readParticles(layer, name, layerCtx);
      } else {
        throw std::invalid_argument("unknown animation layer type: " + type);
      }

      result.push_back(std::move(node));
    }

    std::ranges::stable_sort(result, {},
                             &render::AnimationComposition::Layer::order);
    return result;
  }
};

const render::AnimationComposition::ParticleEmitter *
firstParticles(std::span<const render::AnimationComposition::Layer> layers) {
  for (const auto &layer : layers) {
    if (layer.type == render::AnimationComposition::Layer::Type::Particles &&
        layer.particles) {
      return &*layer.particles;
    }
    if (layer.type == render::AnimationComposition::Layer::Type::Group) {
      if (const auto *found = firstParticles(layer.children)) {
        return found;
      }
    }
  }
  return nullptr;
}
} // namespace

AnimationAsset
AnimationAsset::read(const AnimationAssets &assets, Cache &cache,
                     std::span<const std::string_view> variants) {
  Json data = assets.definition;
  require(data.is_object(), "animation definition must be an object");

  if (!variants.empty()) {
    if (const auto it = data.find("variants");
        it != data.end() && it->is_object()) {
      const Json variantMap = *it;
      for (const auto name : variants) {
        const auto v = variantMap.find(std::string(name));
        if (v != variantMap.end()) {
          require(v->is_object(), "animation variant must be an object");
          data.merge_patch(*v);
        }
      }
    }
  }

  AnimationAsset result;
  auto &comp = result.composition_;

  if (data.contains("duration")) {
    comp.duration = animation::number(data.at("duration"), 1e-4f, 60.f);
  }
  comp.loop = data.value("loop", false);
  if (data.contains("bpm")) {
    comp.bpm = animation::number(data.at("bpm"), 1e-3f, 1000.f);
  }
  if (const auto space = data.find("space"); space != data.end()) {
    require(space->is_object(), "space must be an object");
    if (space->contains("size")) {
      comp.spaceSize = animation::point(space->at("size"), 1e-3f);
    }
    if (space->contains("referenceWidth")) {
      comp.referenceWidth = animation::number(space->at("referenceWidth"), 1);
    }
    if (space->contains("referenceSize")) {
      comp.referenceSize = animation::number(space->at("referenceSize"), 1);
    }
  }

  const TrackContext clipCtx{.duration =
                                 comp.duration > 0 ? comp.duration : 1.0,
                             .bpm = comp.bpm,
                             .unbounded = comp.duration <= 0};
  if (data.contains("opacity")) {
    comp.opacity = readAnimationTrack(data.at("opacity"), clipCtx);
  }

  std::map<std::string, std::size_t> meshIds;
  if (const auto meshes = data.find("meshes");
      meshes != data.end() && !meshes->empty()) {
    require(!assets.vertices.empty() && meshes->is_object() &&
                meshes->size() <= 128u,
            "meshes require a valid vertices buffer");
    auto &buffer = cache.buffers[assets.vertices];
    if (!buffer) {
      buffer = std::make_shared<std::vector<render::Point>>(
          readPoints(assets.vertices));
    }
    result.vertices_ = buffer;
    for (const auto &[name, definition] : meshes->items()) {
      require(!name.empty(), "empty mesh name");
      meshIds.emplace(name, comp.meshes.size());
      auto &mesh = comp.meshes.emplace_back();
      const auto &uv = definition.at("uv");
      const auto &indices = definition.at("indices");
      require(uv.is_array() && !uv.empty() && uv.size() <= 65536u &&
                  indices.is_array() && !indices.empty() &&
                  indices.size() % 3 == 0 && indices.size() <= 393216u,
              "invalid mesh uv or indices");
      for (const auto &value : uv) {
        const auto p = animation::point(value);
        mesh.uv.push_back(
            {std::clamp(p.x, 0.f, 1.f), std::clamp(p.y, 0.f, 1.f)});
      }
      for (const auto &index : indices) {
        require(index.is_number_unsigned() &&
                    index.get<std::uint64_t>() < uv.size(),
                "mesh index out of range");
        mesh.indices.push_back(index.get<int>());
      }
      require(definition.at("offset").is_number_unsigned() &&
                  definition.at("frames").is_number_unsigned(),
              "invalid mesh offset or frames");
      const auto offset = definition.at("offset").get<std::uint64_t>();
      const auto frames = definition.at("frames").get<std::uint64_t>();
      require(offset % 8 == 0 && offset / 8 < result.vertices_->size() &&
                  frames > 0 &&
                  frames <= (result.vertices_->size() - offset / 8) / uv.size(),
              "mesh vertex slice out of bounds");
      mesh.vertices = std::span<const render::Point>(*buffer).subspan(
          static_cast<std::size_t>(offset / 8),
          static_cast<std::size_t>(frames) * uv.size());
      mesh.frames = static_cast<std::size_t>(frames);
    }
  }

  const Json *presets = nullptr;
  if (const auto it = data.find("presets"); it != data.end()) {
    require(it->is_object() && it->size() <= 64u, "invalid presets map");
    presets = &*it;
  }

  ReadState state{
      .assets = assets,
      .presets = presets,
      .meshIds = meshIds,
      .textures = result.textures_,
      .clipCtx = clipCtx,
      .referenceWidth = comp.referenceWidth,
  };
  comp.layers = state.readLayerMap(data.at("layers"), 0);

  if (const auto meta = data.find("meta"); meta != data.end()) {
    require(meta->is_object(), "meta must be an object");
    if (meta->contains("textWhiteMix")) {
      comp.meta.textWhiteMix =
          animation::number(meta->at("textWhiteMix"), 0, 1);
    }
    if (meta->contains("textColor")) {
      comp.meta.textColor = readColorValue(meta->at("textColor"));
    }
  }
  if (!comp.meta.textColor) {
    if (const auto *em = firstParticles(comp.layers)) {
      const auto lo = em->tint.sample(0, 0);
      const auto hi = em->tint.sample(0, 1);
      const float mix = comp.meta.textWhiteMix;
      const auto ch = [&](float a, float b) {
        return std::round(255.f * std::lerp((a + b) / 2.f, 1.f, mix)) / 255.f;
      };
      comp.meta.textColor =
          render::Color{ch(lo.r, hi.r), ch(lo.g, hi.g), ch(lo.b, hi.b), 1.f};
    }
  }

  return result;
}

AnimationAsset
AnimationAsset::read(const AnimationAssets &assets,
                     std::span<const std::string_view> variants) {
  Cache cache;
  return read(assets, cache, variants);
}
} // namespace dnx
