#include "dnx/animation_scene.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace dnx {
namespace {
using Json = nlohmann::json;

void require(bool valid) {
  if (!valid)
    throw std::invalid_argument("invalid animation scene");
}
Point point(const Json &data) {
  require(data.is_array() && data.size() == 2);
  Point result{data.at(0), data.at(1)};
  require(std::isfinite(result.x) && std::isfinite(result.y));
  return result;
}

std::vector<Point> readPoints(const ResourceId &file) {
  auto stream = resources().open(file);
  const auto bytes = SDL_GetIOSize(stream.get());
  require(bytes > 0 && bytes <= 16 * 1024 * 1024 && bytes % 8 == 0);
  static_assert(sizeof(Point) == 8 && sizeof(float) == 4);
  std::vector<Point> result(static_cast<std::size_t>(bytes) / 8);
  require(SDL_ReadIO(stream.get(), result.data(), bytes) ==
          static_cast<std::size_t>(bytes));
  for (auto &p : result) {
    if constexpr (std::endian::native == std::endian::big) {
      p.x = SDL_SwapFloatLE(p.x);
      p.y = SDL_SwapFloatLE(p.y);
    }
    require(std::isfinite(p.x) && std::isfinite(p.y));
  }
  return result;
}
} // namespace

AnimationScene AnimationScene::read(const AnimationAssets &assets,
                                    Cache &cache) {
  const auto &data = assets.definition;
  const auto &vertices = assets.vertices;
  AnimationScene scene;
  if (const auto meshes = data.find("meshes");
      meshes != data.end() && !meshes->empty()) {
    require(!vertices.empty() && meshes->is_object() && meshes->size() <= 128);
    auto &buffer = cache.buffers[vertices];
    if (!buffer)
      buffer = std::make_shared<std::vector<Point>>(readPoints(vertices));
    scene.vertices_ = buffer;
    for (const auto &[name, definition] : meshes->items()) {
      require(!name.empty());
      auto &mesh = scene.meshes_[name];
      const auto &uv = definition.at("uv");
      const auto &indices = definition.at("indices");
      require(uv.is_array() && !uv.empty() && uv.size() <= 65536 &&
              indices.is_array() && !indices.empty() &&
              indices.size() % 3 == 0 && indices.size() <= 393216);
      for (const auto &value : uv) {
        auto p = point(value);
        mesh.uv.push_back(
            {std::clamp(p.x, 0.f, 1.f), std::clamp(p.y, 0.f, 1.f)});
      }
      for (const auto &index : indices) {
        require(index.is_number_unsigned() &&
                index.get<std::uint64_t>() < uv.size());
        mesh.indices.push_back(index.get<int>());
      }
      require(definition.at("offset").is_number_unsigned() &&
              definition.at("frames").is_number_unsigned());
      const auto offset = definition.at("offset").get<std::uint64_t>();
      const auto frames = definition.at("frames").get<std::uint64_t>();
      require(offset % 8 == 0 && offset / 8 < scene.vertices_->size() &&
              frames > 0 &&
              frames <= (scene.vertices_->size() - offset / 8) / uv.size());
      mesh.offset = static_cast<std::size_t>(offset / 8);
      mesh.frames = static_cast<std::size_t>(frames);
      scene.scratch_.reserve(std::max(scene.scratch_.capacity(), uv.size()));
    }
  }
  scene.timeline_ = AnimationClip::read(data);
  scene.timeline_.track("opacity");
  scene.timeline_.track("shade");
  const auto &layers = data.at("layers");
  require(layers.is_object() && !layers.empty() && layers.size() <= 128);
  for (const auto &layer : layers) {
    auto &node = scene.layers_.emplace_back();
    node.order = layer.value("order", 0);
    const auto texture = layer.at("texture").get<std::string>();
    node.texture = assets.textures.at(texture);
    const auto blend = layer.value("blend", "alpha");
    require(blend == "alpha" || blend == "add");
    if (blend == "add")
      node.blend = SDL_BLENDMODE_ADD;
    if (const auto color = layer.find("color"); color != layer.end()) {
      const auto rgb = color->get<std::array<float, 3>>();
      node.color = {rgb[0], rgb[1], rgb[2], 1};
    }
    if (layer.at("type") == "mesh") {
      node.geometry = layer.at("geometry").get<std::string>();
      require(scene.meshes_.contains(node.geometry));
      scene.timeline_.track("frame");
    } else {
      require(layer.at("type") == "sprite");
      node.size = point(layer.at("size"));
      if (layer.contains("pivot"))
        node.pivot = point(layer.at("pivot"));
    }
    const auto &tracks = layer.at("tracks");
    require(tracks.is_object());
    const auto track = [&](const char *key, float fallback) {
      const auto it = tracks.find(key);
      return AnimationTrack::read(it == tracks.end() ? Json(fallback) : *it,
                                  scene.timeline_.duration());
    };
    node.x = track("x", 0);
    node.y = track("y", 0);
    node.scaleX = track("scaleX", 1);
    node.scaleY = track("scaleY", 1);
    node.rotation = track("rotation", 0);
    node.opacity = track("opacity", 1);
  }
  std::ranges::stable_sort(scene.layers_, {}, &Layer::order);
  return scene;
}

void AnimationScene::draw(Renderer &r, double elapsed) {
  const auto &timeline = timeline_;
  const double time = timeline.localTime(elapsed);
  const float opacity =
      std::clamp(timeline.track("opacity").sample(time), 0.f, 1.f);
  const float shade =
      std::clamp(timeline.track("shade").sample(time), 0.f, 1.f);
  if (shade > 0)
    r.fillRect(0, 0, r.logicalW(), r.logicalH(),
               {0, 0, 0, static_cast<Uint8>(255 * shade * opacity)});
  for (const auto &node : layers_) {
    auto color = node.color;
    color.a = opacity * std::clamp(node.opacity.sample(time), 0.f, 1.f);
    if (!(color.a > 0))
      continue;
    const auto &texture = *node.texture;
    SDL_SetTextureBlendMode(texture.tex, node.blend);
    const Point origin{node.x.sample(time), node.y.sample(time)};
    const Point scale{node.scaleX.sample(time), node.scaleY.sample(time)};
    const float rotation = node.rotation.sample(time);
    if (node.geometry.empty()) {
      r.drawWorldTexture(texture, origin,
                         {scale.x * node.size.x, scale.y * node.size.y},
                         node.pivot, rotation, color);
      continue;
    }
    const auto &mesh = meshes_.at(node.geometry);
    const float sample = timeline.track("frame").sample(time);
    if (!std::isfinite(sample))
      continue;
    const float frame =
        std::clamp(sample, 0.f, static_cast<float>(mesh.frames - 1));
    const auto first = static_cast<std::size_t>(frame);
    const auto second = std::min(first + 1, mesh.frames - 1);
    const auto fraction = frame - static_cast<float>(first);
    const float angle = rotation * std::numbers::pi_v<float> / 180.f;
    const float cs = std::cos(angle), sn = std::sin(angle);
    scratch_.resize(mesh.uv.size());
    for (std::size_t i = 0; i < scratch_.size(); ++i) {
      const auto a = (*vertices_)[mesh.offset + first * scratch_.size() + i];
      const auto b = (*vertices_)[mesh.offset + second * scratch_.size() + i];
      const float x = std::lerp(a.x, b.x, fraction) * scale.x;
      const float y = std::lerp(a.y, b.y, fraction) * scale.y;
      scratch_[i] = {origin.x + x * cs - y * sn, origin.y + x * sn + y * cs};
    }
    r.drawWorldGeometry(texture, scratch_, mesh.uv, mesh.indices, color);
  }
}
} // namespace dnx
