#include "dnx/bga_mesh_scene.h"
#include "bga_mesh_gpu.h"
#include "bga_mesh_material.h"
#include "dnx/bga.h"
#include "dnx/json.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <random>
#include <unordered_map>

namespace dnx {
namespace {
glm::vec3 vector3(const nlohmann::json &value) {
  return {value.at(0), value.at(1), value.at(2)};
}
struct Vertex {
  glm::vec3 position, normal;
  glm::vec2 uv;
};
Vertex interpolate(const Vertex &a, const Vertex &b, float t) {
  return {glm::mix(a.position, b.position, t), glm::mix(a.normal, b.normal, t),
          glm::mix(a.uv, b.uv, t)};
}
std::vector<Vertex> clip(std::vector<Vertex> polygon, float plane, bool near) {
  std::vector<Vertex> result;
  for (std::size_t i = 0; i < polygon.size(); ++i) {
    const auto &a = polygon[i];
    const auto &b = polygon[(i + 1) % polygon.size()];
    const bool insideA = near ? a.position.z >= plane : a.position.z <= plane;
    const bool insideB = near ? b.position.z >= plane : b.position.z <= plane;
    if (insideA) {
      result.push_back(a);
    }
    if (insideA != insideB) {
      result.push_back(interpolate(
          a, b, (plane - a.position.z) / (b.position.z - a.position.z)));
    }
  }
  return result;
}
SDL_FColor color(glm::vec3 rgb) {
  rgb = glm::clamp(rgb, glm::vec3(0), glm::vec3(1));
  return {rgb.r, rgb.g, rgb.b, 1};
}
} // namespace

struct BgaMeshScene::Impl {
  std::unique_ptr<BgaMeshGpu> gpu;
  struct DistanceScale {
    glm::vec3 origin;
    float range, offset, probability;
    std::uint32_t seed;
    BgaCurve curve;
  };
  struct Mesh {
    std::shared_ptr<Texture> image;
    std::vector<Vertex> vertices;
    std::vector<int> indices;
    glm::vec3 tint, fogColor, rim;
    float fogStart, fogEnd, glowBoost;
    bool glow, flat;
    BgaMeshBlend blend;
    std::optional<DistanceScale> distanceScale;
  };
  std::vector<Mesh> meshes;
  Texture white;
  glm::vec3 start, end;
  glm::mat3 rotation;
  float cycle, fov, nearPlane, farPlane, frequency, fadeIn;
};

BgaMeshScene::BgaMeshScene(Renderer &renderer, const ResourceId &file,
                           const nlohmann::json &data)
    : impl_(std::make_unique<Impl>()) {
  auto &scene = *impl_;
  if (SDL_GetGPURendererDevice(renderer.handle())) {
    try {
      scene.gpu = std::make_unique<BgaMeshGpu>(renderer, file, data);
      return;
    } catch (const std::exception &error) {
      SDL_Log("BGA GPU initialization failed; using CPU geometry: %s",
              error.what());
    }
  }
  const auto &camera = data.at("camera");
  scene.start = vector3(camera.at("start"));
  scene.end = vector3(camera.at("end"));
  const auto q = camera.at("quaternion").get<std::array<float, 4>>();
  scene.rotation = glm::mat3_cast(glm::quat(q[3], q[0], q[1], q[2]));
  scene.cycle = camera.at("cycle");
  scene.fov = camera.at("fov");
  scene.nearPlane = camera.at("near");
  scene.farPlane = camera.at("far");
  scene.frequency = data.at("frequency");
  scene.fadeIn = data.at("fadeIn");
  scene.white =
      renderer.createImage(file.parent() / data.at("white").get<std::string>());
  std::unordered_map<std::string, std::shared_ptr<Texture>> textures;
  for (const auto &entry : data.at("meshes")) {
    if (bgaMeshIsRing(entry)) {
      continue;
    }
    const auto path = file.parent() / entry.at("image").get<std::string>();
    const auto [texture, inserted] = textures.try_emplace(path.uri());
    if (inserted) {
      texture->second = std::make_shared<Texture>(renderer.createImage(path));
    }
    Impl::Mesh mesh;
    mesh.image = texture->second;
    const auto &positions = entry.at("vertices"),
               &normals = entry.at("normals"), &uv = entry.at("uv");
    mesh.vertices.reserve(positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
      mesh.vertices.push_back(
          {vector3(positions[i]), vector3(normals[i]), {uv[i][0], uv[i][1]}});
    }
    mesh.indices = entry.at("triangles").get<std::vector<int>>();
    mesh.tint = vector3(entry.at("color"));
    mesh.fogColor = vector3(entry.at("fogColor"));
    mesh.rim = vector3(entry.at("rim"));
    mesh.fogStart = entry.at("fog")[0];
    mesh.fogEnd = entry.at("fog")[1];
    mesh.glowBoost = entry.at("glowBoost");
    mesh.glow = entry.at("surface") == "glow";
    mesh.flat = entry.at("surface") == "flat";
    mesh.blend = bgaMeshBlend(entry);
    if (entry.contains("distanceScale")) {
      const auto &input = entry.at("distanceScale");
      Impl::DistanceScale scale{
          vector3(input.at("origin")), input.at("range"), input.at("offset"),
          input.at("probability"),     input.at("seed"),  {}};
      for (const auto &key : input.at("curve")) {
        scale.curve.keys.push_back({key.at(0), key.at(1), key.at(2), key.at(3),
                                    BgaInterpolation::Hermite});
      }
      mesh.distanceScale = std::move(scale);
    }
    scene.meshes.push_back(std::move(mesh));
  }
}
BgaMeshScene::~BgaMeshScene() = default;

void BgaMeshScene::draw(Renderer &renderer, double seconds) const {
  const auto &scene = *impl_;
  if (scene.gpu) {
    scene.gpu->draw(renderer, seconds);
    return;
  }
  const float time = static_cast<float>(std::max(0.0, seconds));
  const auto camera =
      glm::mix(scene.start, scene.end, std::fmod(time / scene.cycle, 1.f));
  const auto view = glm::transpose(scene.rotation);
  const float focal = 540 / std::tan(glm::radians(scene.fov) / 2);
  const float screenScale = renderer.logicalH() / 1080.f;
  const float fade = scene.fadeIn > 0 ? std::min(1.f, time / scene.fadeIn) : 1;
  struct Triangle {
    const Impl::Mesh *mesh;
    std::array<Vertex, 3> vertices;
    float depth;
  };
  std::vector<Triangle> triangles;
  for (const auto &mesh : scene.meshes) {
    float scale = 1;
    if (mesh.distanceScale) {
      const auto &distance = *mesh.distanceScale;
      std::minstd_rand random(distance.seed +
                              static_cast<std::uint32_t>(time / scene.cycle));
      if (std::generate_canonical<float, 24>(random) >= distance.probability) {
        continue;
      }
      const float t =
          (glm::distance(camera, distance.origin) - distance.offset) /
          distance.range;
      scale = t < 0 ? 1 : t > 1 ? 0 : distance.curve.sample(t);
      if (scale == 0) {
        continue;
      }
    }
    std::vector<Vertex> transformed;
    transformed.reserve(mesh.vertices.size());
    for (auto vertex : mesh.vertices) {
      if (mesh.distanceScale) {
        vertex.position =
            mesh.distanceScale->origin +
            (vertex.position - mesh.distanceScale->origin) * scale;
      }
      vertex.position = view * (vertex.position - camera);
      vertex.normal = view * vertex.normal;
      transformed.push_back(vertex);
    }
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
      const std::array triangle{transformed[mesh.indices[i]],
                                transformed[mesh.indices[i + 1]],
                                transformed[mesh.indices[i + 2]]};
      const auto center =
          (triangle[0].position + triangle[1].position + triangle[2].position) /
          3.f;
      const auto normal =
          triangle[0].normal + triangle[1].normal + triangle[2].normal;
      if (glm::dot(normal, -center) <= 0) {
        continue;
      }
      const auto [minimum, maximum] = std::ranges::minmax(
          triangle, {}, [](const Vertex &v) { return v.position.z; });
      if (maximum.position.z < scene.nearPlane ||
          minimum.position.z > scene.farPlane) {
        continue;
      }
      if (minimum.position.z >= scene.nearPlane &&
          maximum.position.z <= scene.farPlane) {
        triangles.push_back({&mesh, triangle, center.z});
        continue;
      }
      auto polygon =
          clip(clip(std::vector<Vertex>(triangle.begin(), triangle.end()),
                    scene.nearPlane, true),
               scene.farPlane, false);
      for (std::size_t j = 1; j + 1 < polygon.size(); ++j) {
        triangles.push_back({&mesh,
                             {polygon[0], polygon[j], polygon[j + 1]},
                             (polygon[0].position.z + polygon[j].position.z +
                              polygon[j + 1].position.z) /
                                 3});
      }
    }
  }
  std::ranges::stable_sort(triangles, [](const auto &a, const auto &b) {
    return a.depth > b.depth;
  });
  const Impl::Mesh *current = nullptr;
  std::vector<SDL_Vertex> textured, additive;
  const auto flush = [&] {
    if (!textured.empty()) {
      auto blend = current->blend == BgaMeshBlend::Add ? SDL_BLENDMODE_ADD
                                                       : SDL_BLENDMODE_BLEND;
      if (current->blend == BgaMeshBlend::Screen) {
        blend = SDL_ComposeCustomBlendMode(
            SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_COLOR,
            SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ZERO, SDL_BLENDFACTOR_ONE,
            SDL_BLENDOPERATION_ADD);
        if (!SDL_SetTextureBlendMode(current->image->tex, blend)) {
          // Software SDL has no custom blending. The flat ring shader is a
          // constant color, so MOD(1-src) then ADD(src) gives the same Screen.
          if (!current->flat) {
            throw std::runtime_error(
                "Screen BGA material requires custom blending");
          }
          for (auto &vertex : textured) {
            vertex.color.r = 1 - vertex.color.r;
            vertex.color.g = 1 - vertex.color.g;
            vertex.color.b = 1 - vertex.color.b;
          }
          SDL_SetTextureBlendMode(scene.white.tex, SDL_BLENDMODE_MOD);
          SDL_RenderGeometry(renderer.handle(), scene.white.tex,
                             textured.data(), static_cast<int>(textured.size()),
                             nullptr, 0);
          for (auto &vertex : textured) {
            vertex.color.r = 1 - vertex.color.r;
            vertex.color.g = 1 - vertex.color.g;
            vertex.color.b = 1 - vertex.color.b;
          }
          blend = SDL_BLENDMODE_ADD;
        }
      }
      SDL_SetTextureBlendMode(current->image->tex, blend);
      SDL_RenderGeometry(renderer.handle(), current->image->tex,
                         textured.data(), static_cast<int>(textured.size()),
                         nullptr, 0);
      SDL_SetTextureBlendMode(scene.white.tex, SDL_BLENDMODE_ADD);
      SDL_RenderGeometry(renderer.handle(), scene.white.tex, additive.data(),
                         static_cast<int>(additive.size()), nullptr, 0);
      textured.clear();
      additive.clear();
    }
  };
  for (const auto &triangle : triangles) {
    if (current != triangle.mesh) {
      flush();
      current = triangle.mesh;
    }
    for (const auto &vertex : triangle.vertices) {
      const auto &p = vertex.position;
      const float distance = glm::length(p);
      const float fog =
          current->flat ? 0
                        : std::clamp((distance - current->fogStart) /
                                         (current->fogEnd - current->fogStart),
                                     0.f, 1.f);
      const auto world = scene.rotation * p + camera;
      const float pulse =
          current->glow
              ? (.15f * std::sin(world.z * .25f + time * scene.frequency) +
                 .45f) *
                    current->glowBoost
              : 1;
      const float rim =
          current->flat || current->glow
              ? 0
              : std::pow(
                    1 - std::max(0.f, glm::dot(glm::normalize(vertex.normal),
                                               -p / distance)),
                    4);
      const SDL_FPoint point{(960 + p.x * focal / p.z) * screenScale,
                             (540 - p.y * focal / p.z) * screenScale};
      textured.push_back({point,
                          color(current->tint * ((1 - fog) * pulse * fade)),
                          {vertex.uv.x, vertex.uv.y}});
      additive.push_back(
          {point,
           color((current->rim * (rim * (1 - fog)) + current->fogColor * fog) *
                 fade),
           {0, 0}});
    }
  }
  flush();
}
} // namespace dnx
