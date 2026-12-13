#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

#include <dnx/animation_reader.h>
#include <dnx/animation_scene.h>
#include <dnx/theme.h>
#include "assets/animation_values.h"

namespace dnx {
namespace {
using Json = nlohmann::json;

void require(bool valid) {
  if (!valid) {
    throw std::invalid_argument("invalid animation scene");
  }
}

render::Point point(const Json &data) {
  require(data.is_array() && data.size() == 2);
  render::Point result{data.at(0), data.at(1)};
  require(std::isfinite(result.x) && std::isfinite(result.y));
  return result;
}

std::vector<render::Point> readPoints(const ResourceId &file) {
  auto stream = resources().open(file);
  const auto bytes = stream.size();
  require(bytes > 0 && bytes <= 16 * 1024 * 1024 && bytes % 8 == 0);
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
  auto &clip = scene.clip_;
  std::map<std::string, std::size_t> meshIds;

  if (const auto meshes = data.find("meshes");

      meshes != data.end() && !meshes->empty()) {
    require(!vertices.empty() && meshes->is_object() && meshes->size() <= 128);
    auto &buffer = cache.buffers[vertices];
    if (!buffer) {
      buffer =
          std::make_shared<std::vector<render::Point>>(readPoints(vertices));
    }
    scene.vertices_ = buffer;
    for (const auto &[name, definition] : meshes->items()) {
      require(!name.empty());
      meshIds.emplace(name, clip.meshes.size());
      auto &mesh = clip.meshes.emplace_back();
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
      mesh.vertices = std::span<const render::Point>(*buffer).subspan(
          static_cast<std::size_t>(offset / 8),
          static_cast<std::size_t>(frames) * uv.size());
      mesh.frames = static_cast<std::size_t>(frames);
    }
  }
  clip.timeline = readAnimationClip(data);
  clip.timeline.track("opacity");
  clip.timeline.track("shade");
  const auto &layers = data.at("layers");
  require(layers.is_object() && !layers.empty() && layers.size() <= 128);

  for (const auto &layer : layers) {
    auto &node = clip.layers.emplace_back();
    node.order = layer.value("order", 0);
    const auto texture = layer.at("texture").get<std::string>();
    scene.textures_.push_back(assets.textures.at(texture));
    node.texture = scene.textures_.back()->view();
    node.blend = animation::blend(layer);

    if (const auto color = layer.find("color"); color != layer.end()) {
      const auto rgb = color->get<std::array<float, 3>>();
      node.color = {rgb[0], rgb[1], rgb[2], 1};
    }

    if (layer.at("type") == "mesh") {
      node.geometry = meshIds.at(layer.at("geometry").get<std::string>());
      clip.timeline.track("frame");
    } else {
      require(layer.at("type") == "sprite");
      node.size = point(layer.at("size"));
      if (layer.contains("pivot")) {
        node.pivot = point(layer.at("pivot"));
      }
    }

    const auto &tracks = layer.at("tracks");
    require(tracks.is_object());
    const auto track = [&](const char *key, float fallback) {
      const auto it = tracks.find(key);
      return readAnimationTrack(it == tracks.end() ? Json(fallback) : *it,
                                clip.timeline.duration());
    };
    node.x = track("x", 0);
    node.y = track("y", 0);
    node.scaleX = track("scaleX", 1);
    node.scaleY = track("scaleY", 1);
    node.rotation = track("rotation", 0);
    node.opacity = track("opacity", 1);
  }

  std::ranges::stable_sort(clip.layers, {}, &render::LayeredClip::Layer::order);
  return scene;
}

} // namespace dnx
