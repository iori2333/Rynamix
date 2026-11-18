#include "bga_mesh_gpu.h"
#include "bga_mesh_material.h"
#include "dnx/bga.h"
#include "shaders/bga_mesh_shaders.inc"
#include "stb_image.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <random>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace dnx {
namespace {
template <class T, void (*Release)(SDL_GPUDevice *, T *)> struct GpuRelease {
  SDL_GPUDevice *device;
  void operator()(T *value) const { Release(device, value); }
};
template <class T, void (*Release)(SDL_GPUDevice *, T *)>
using GpuPtr = std::unique_ptr<T, GpuRelease<T, Release>>;
using Buffer = GpuPtr<SDL_GPUBuffer, SDL_ReleaseGPUBuffer>;
using Image = GpuPtr<SDL_GPUTexture, SDL_ReleaseGPUTexture>;
using Shader = GpuPtr<SDL_GPUShader, SDL_ReleaseGPUShader>;
using Pipeline =
    GpuPtr<SDL_GPUGraphicsPipeline, SDL_ReleaseGPUGraphicsPipeline>;
using Sampler = GpuPtr<SDL_GPUSampler, SDL_ReleaseGPUSampler>;
using Transfer = GpuPtr<SDL_GPUTransferBuffer, SDL_ReleaseGPUTransferBuffer>;

template <class T> T *checked(T *value) {
  if (!value) {
    throw std::runtime_error(SDL_GetError());
  }
  return value;
}
void checked(bool success) {
  if (!success) {
    throw std::runtime_error(SDL_GetError());
  }
}
struct CancelCommand {
  void operator()(SDL_GPUCommandBuffer *command) const {
    SDL_CancelGPUCommandBuffer(command);
  }
};
using Command = std::unique_ptr<SDL_GPUCommandBuffer, CancelCommand>;

glm::vec3 vector3(const nlohmann::json &value) {
  return {value.at(0), value.at(1), value.at(2)};
}
struct Vertex {
  glm::vec3 position, normal;
  glm::vec2 uv;
};
struct CameraUniform {
  glm::mat4 view;
  glm::vec4 position, projection, originScale;
};
struct MaterialUniform {
  glm::vec4 tint, fogColor, rimColor, surface, effect;
};
static_assert(sizeof(Vertex) == 32 && sizeof(CameraUniform) == 112 &&
              sizeof(MaterialUniform) == 80);

Shader shader(SDL_GPUDevice *device, bool vertex) {
  const auto formats = SDL_GetGPUShaderFormats(device);
  SDL_GPUShaderCreateInfo info{};
  if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
    info.code = vertex ? bga_shaders::vert_dxil : bga_shaders::frag_dxil;
    info.code_size = vertex ? sizeof(bga_shaders::vert_dxil)
                            : sizeof(bga_shaders::frag_dxil);
    info.format = SDL_GPU_SHADERFORMAT_DXIL;
  } else if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
    info.code = vertex ? bga_shaders::vert_spirv : bga_shaders::frag_spirv;
    info.code_size = vertex ? sizeof(bga_shaders::vert_spirv)
                            : sizeof(bga_shaders::frag_spirv);
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
  } else {
    throw std::runtime_error("BGA shaders require DXIL or SPIR-V support");
  }
  info.entrypoint = "main";
  info.stage =
      vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT;
  info.num_uniform_buffers = 1;
  info.num_samplers = vertex ? 0 : 1;
  return Shader(checked(SDL_CreateGPUShader(device, &info)), {device});
}

Buffer uploadBuffer(SDL_GPUDevice *device, std::span<const std::byte> bytes,
                    SDL_GPUBufferUsageFlags usage) {
  const auto size = static_cast<Uint32>(bytes.size());
  const SDL_GPUBufferCreateInfo info{usage, size, 0};
  Buffer result(checked(SDL_CreateGPUBuffer(device, &info)), {device});
  const SDL_GPUTransferBufferCreateInfo transferInfo{
      SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
  Transfer transfer(checked(SDL_CreateGPUTransferBuffer(device, &transferInfo)),
                    {device});
  auto *mapped =
      checked(SDL_MapGPUTransferBuffer(device, transfer.get(), false));
  std::memcpy(mapped, bytes.data(), size);
  SDL_UnmapGPUTransferBuffer(device, transfer.get());
  Command command(checked(SDL_AcquireGPUCommandBuffer(device)));
  auto *copy = checked(SDL_BeginGPUCopyPass(command.get()));
  const SDL_GPUTransferBufferLocation source{transfer.get(), 0};
  const SDL_GPUBufferRegion destination{result.get(), 0, size};
  SDL_UploadToGPUBuffer(copy, &source, &destination, false);
  SDL_EndGPUCopyPass(copy);
  checked(SDL_SubmitGPUCommandBuffer(command.release()));
  return result;
}

Image createTexture(SDL_GPUDevice *device, int width, int height,
                    SDL_GPUTextureFormat format,
                    SDL_GPUTextureUsageFlags usage) {
  SDL_GPUTextureCreateInfo info{};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = format;
  info.usage = usage;
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.sample_count = SDL_GPU_SAMPLECOUNT_1;
  return Image(checked(SDL_CreateGPUTexture(device, &info)), {device});
}

Image loadImage(SDL_GPUDevice *device, const ResourceId &file) {
  const auto bytes = resources().read(file);
  int width, height, channels;
  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
      stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()),
                            &width, &height, &channels, 4),
      stbi_image_free);
  if (!pixels) {
    throw std::runtime_error(file.uri() + ": " + stbi_failure_reason());
  }
  // Depth writes are valid for opaque surfaces. Preserve the existing painter
  // path for future scenes containing translucent textures.
  for (std::size_t i = 3; i < static_cast<std::size_t>(width) * height * 4;
       i += 4) {
    if (pixels.get()[i] != 255) {
      throw std::runtime_error("Translucent BGA texture requires CPU fallback");
    }
  }
  auto image =
      createTexture(device, width, height, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                    SDL_GPU_TEXTUREUSAGE_SAMPLER);
  const SDL_GPUTransferBufferCreateInfo info{
      SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
      static_cast<Uint32>(width * height * 4), 0};
  Transfer transfer(checked(SDL_CreateGPUTransferBuffer(device, &info)),
                    {device});
  auto *mapped =
      checked(SDL_MapGPUTransferBuffer(device, transfer.get(), false));
  std::memcpy(mapped, pixels.get(), info.size);
  SDL_UnmapGPUTransferBuffer(device, transfer.get());
  Command command(checked(SDL_AcquireGPUCommandBuffer(device)));
  auto *copy = checked(SDL_BeginGPUCopyPass(command.get()));
  const SDL_GPUTextureTransferInfo source{transfer.get(), 0,
                                          static_cast<Uint32>(width),
                                          static_cast<Uint32>(height)};
  SDL_GPUTextureRegion destination{};
  destination.texture = image.get();
  destination.w = width;
  destination.h = height;
  destination.d = 1;
  SDL_UploadToGPUTexture(copy, &source, &destination, false);
  SDL_EndGPUCopyPass(copy);
  checked(SDL_SubmitGPUCommandBuffer(command.release()));
  return image;
}
} // namespace

struct BgaMeshGpu::Impl {
  struct DistanceScale {
    glm::vec3 origin;
    float range, offset, probability;
    std::uint32_t seed;
    BgaCurve curve;
  };
  struct Mesh {
    Buffer vertices, indices;
    std::shared_ptr<SDL_GPUTexture> image;
    Uint32 indexCount;
    MaterialUniform material;
    bool glow;
    BgaMeshBlend blend;
    glm::vec3 center;
    std::optional<DistanceScale> distanceScale;
  };
  SDL_GPUDevice *device;
  Pipeline opaque, additive, screen;
  Sampler sampler;
  Image target, depth;
  Texture output;
  std::vector<Mesh> meshes;
  glm::vec3 start, end;
  CameraUniform camera{};
  float cycle, frequency, fadeIn;

  explicit Impl(SDL_GPUDevice *gpu)
      : device(gpu), opaque(nullptr, {gpu}), additive(nullptr, {gpu}),
        screen(nullptr, {gpu}), sampler(nullptr, {gpu}), target(nullptr, {gpu}),
        depth(nullptr, {gpu}) {}

  void resize(Renderer &renderer) {
    int width, height;
    checked(SDL_GetRenderOutputSize(renderer.handle(), &width, &height));
    // Allocate at the pixel density of the logical canvas, excluding letterbox.
    const float scale =
        std::min(width / static_cast<float>(renderer.logicalW()),
                 height / static_cast<float>(renderer.logicalH()));
    width = std::max(1, static_cast<int>(renderer.logicalW() * scale));
    height = std::max(1, static_cast<int>(renderer.logicalH() * scale));
    if (width == output.w && height == output.h) {
      return;
    }
    auto color = createTexture(
        device, width, height, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    auto z =
        createTexture(device, width, height, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                      SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    const auto props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER,
                          SDL_PIXELFORMAT_RGBA32);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, width);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, height);
    SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER,
                           color.get());
    Texture wrapped;
    wrapped.tex = SDL_CreateTextureWithProperties(renderer.handle(), props);
    SDL_DestroyProperties(props);
    checked(wrapped.tex);
    wrapped.w = width;
    wrapped.h = height;
    checked(SDL_SetTextureBlendMode(wrapped.tex, SDL_BLENDMODE_NONE));
    checked(SDL_SetTextureScaleMode(wrapped.tex, SDL_SCALEMODE_LINEAR));
    output = std::move(wrapped);
    target = std::move(color);
    depth = std::move(z);
  }
};

BgaMeshGpu::BgaMeshGpu(Renderer &renderer, const ResourceId &file,
                       const nlohmann::json &data)
    : impl_(std::make_unique<Impl>(
          checked(SDL_GetGPURendererDevice(renderer.handle())))) {
  auto &scene = *impl_;
  auto *device = scene.device;
  auto vertexShader = shader(device, true),
       fragmentShader = shader(device, false);
  const SDL_GPUVertexBufferDescription buffer{
      0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
  const std::array<SDL_GPUVertexAttribute, 3> attributes{
      {{0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, position)},
       {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, offsetof(Vertex, normal)},
       {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, uv)}}};
  SDL_GPUColorTargetDescription colorTarget{};
  colorTarget.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  SDL_GPUGraphicsPipelineCreateInfo pipeline{};
  pipeline.vertex_shader = vertexShader.get();
  pipeline.fragment_shader = fragmentShader.get();
  pipeline.vertex_input_state = {&buffer, 1, attributes.data(), 3};
  pipeline.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  pipeline.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
  pipeline.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
  pipeline.rasterizer_state.enable_depth_clip = true;
  pipeline.depth_stencil_state.enable_depth_test = true;
  pipeline.depth_stencil_state.enable_depth_write = true;
  pipeline.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
  pipeline.target_info.color_target_descriptions = &colorTarget;
  pipeline.target_info.num_color_targets = 1;
  pipeline.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
  pipeline.target_info.has_depth_stencil_target = true;
  scene.opaque.reset(checked(SDL_CreateGPUGraphicsPipeline(device, &pipeline)));
  pipeline.depth_stencil_state.enable_depth_write = false;
  colorTarget.blend_state.enable_blend = true;
  colorTarget.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  colorTarget.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  colorTarget.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
  colorTarget.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
  colorTarget.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  colorTarget.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  scene.additive.reset(
      checked(SDL_CreateGPUGraphicsPipeline(device, &pipeline)));
  // Unity's ring material uses Blend One OneMinusSrcColor, ZWrite Off:
  // brighten the existing tunnel without replacing it or occluding glow.
  colorTarget.blend_state.dst_color_blendfactor =
      SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
  scene.screen.reset(checked(SDL_CreateGPUGraphicsPipeline(device, &pipeline)));
  SDL_GPUSamplerCreateInfo sampling{};
  sampling.min_filter = sampling.mag_filter = SDL_GPU_FILTER_LINEAR;
  sampling.address_mode_u = sampling.address_mode_v = sampling.address_mode_w =
      SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  scene.sampler.reset(checked(SDL_CreateGPUSampler(device, &sampling)));
  const auto &camera = data.at("camera");
  scene.start = vector3(camera.at("start"));
  scene.end = vector3(camera.at("end"));
  const auto q = camera.at("quaternion").get<std::array<float, 4>>();
  scene.camera.view = glm::mat4(
      glm::transpose(glm::mat3_cast(glm::quat(q[3], q[0], q[1], q[2]))));
  const float near = camera.at("near"), far = camera.at("far");
  const float focal =
      1 / std::tan(glm::radians(camera.at("fov").get<float>()) / 2);
  scene.camera.projection = {focal * renderer.logicalH() / renderer.logicalW(),
                             focal, far / (far - near),
                             -near * far / (far - near)};
  scene.cycle = camera.at("cycle");
  scene.frequency = data.at("frequency");
  scene.fadeIn = data.at("fadeIn");
  std::unordered_map<std::string, std::shared_ptr<SDL_GPUTexture>> images;
  for (const auto &entry : data.at("meshes")) {
    if (bgaMeshIsRing(entry)) {
      continue;
    }
    const auto path = file.parent() / entry.at("image").get<std::string>();
    const auto [image, inserted] = images.try_emplace(path.uri());
    if (inserted) {
      image->second = loadImage(device, path);
    }
    std::vector<Vertex> vertices;
    glm::vec3 minimum(std::numeric_limits<float>::max()),
        maximum(std::numeric_limits<float>::lowest());
    const auto &positions = entry.at("vertices"),
               &normals = entry.at("normals"), &uv = entry.at("uv");
    vertices.reserve(positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
      vertices.push_back({vector3(positions[i]),
                          vector3(normals.at(i)),
                          {uv.at(i).at(0), uv.at(i).at(1)}});
      minimum = glm::min(minimum, vertices.back().position);
      maximum = glm::max(maximum, vertices.back().position);
    }
    auto indices = entry.at("triangles").get<std::vector<Uint32>>();
    // Some exported meshes have mixed winding. Match their authored normals
    // once at upload, so hardware face culling also works on those triangles.
    for (std::size_t i = 0; i < indices.size(); i += 3) {
      const auto &a = vertices.at(indices.at(i));
      const auto &b = vertices.at(indices.at(i + 1));
      const auto &c = vertices.at(indices.at(i + 2));
      if (glm::dot(glm::cross(b.position - a.position, c.position - a.position),
                   a.normal + b.normal + c.normal) < 0) {
        std::swap(indices[i + 1], indices[i + 2]);
      }
    }
    Impl::Mesh mesh{uploadBuffer(device, std::as_bytes(std::span(vertices)),
                                 SDL_GPU_BUFFERUSAGE_VERTEX),
                    uploadBuffer(device, std::as_bytes(std::span(indices)),
                                 SDL_GPU_BUFFERUSAGE_INDEX),
                    image->second,
                    static_cast<Uint32>(indices.size()),
                    {},
                    entry.at("surface") == "glow",
                    bgaMeshBlend(entry),
                    (minimum + maximum) * .5f,
                    {}};
    mesh.material.tint = glm::vec4(vector3(entry.at("color")), 1);
    mesh.material.fogColor = glm::vec4(vector3(entry.at("fogColor")), 1);
    mesh.material.rimColor = glm::vec4(vector3(entry.at("rim")), 1);
    mesh.material.surface = {entry.at("fog").at(0), entry.at("fog").at(1),
                             entry.at("glowBoost"),
                             mesh.glow                       ? 2.f
                             : entry.at("surface") == "flat" ? 0.f
                                                             : 1.f};
    mesh.material.effect = {0, 0, near, far};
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
  scene.resize(renderer);
}
BgaMeshGpu::~BgaMeshGpu() = default;

void BgaMeshGpu::draw(Renderer &renderer, double seconds) {
  auto &scene = *impl_;
  scene.resize(renderer);
  const float time = static_cast<float>(std::max(0.0, seconds));
  const auto camera =
      glm::mix(scene.start, scene.end, std::fmod(time / scene.cycle, 1.f));
  scene.camera.position = glm::vec4(camera, 0);
  const float fade = scene.fadeIn > 0 ? std::min(1.f, time / scene.fadeIn) : 1;
  struct Item {
    const Impl::Mesh *mesh;
    glm::vec4 originScale;
    float depth;
  };
  std::vector<Item> items;
  items.reserve(scene.meshes.size());
  for (const auto &mesh : scene.meshes) {
    glm::vec4 originScale{0, 0, 0, 1};
    auto center = mesh.center;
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
      const float scale = t < 0 ? 1 : t > 1 ? 0 : distance.curve.sample(t);
      if (scale == 0) {
        continue;
      }
      originScale = glm::vec4(distance.origin, scale);
      center = distance.origin + (center - distance.origin) * scale;
    }
    const auto position = scene.camera.view * glm::vec4(center - camera, 0);
    items.push_back({&mesh, originScale, position.z});
  }
  // Only transparent renderers need ordering, not the tunnel's triangles.
  std::ranges::stable_sort(items, [](const auto &a, const auto &b) {
    const bool solidA = a.mesh->blend == BgaMeshBlend::Opaque;
    const bool solidB = b.mesh->blend == BgaMeshBlend::Opaque;
    return solidA != solidB ? solidA : !solidA && a.depth > b.depth;
  });
  Command command(checked(SDL_AcquireGPUCommandBuffer(scene.device)));
  SDL_GPUColorTargetInfo color{};
  color.texture = scene.target.get();
  color.clear_color.a = 1;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPUDepthStencilTargetInfo depth{};
  depth.texture = scene.depth.get();
  depth.clear_depth = 1;
  depth.load_op = SDL_GPU_LOADOP_CLEAR;
  depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
  depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
  depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  auto *pass =
      checked(SDL_BeginGPURenderPass(command.get(), &color, 1, &depth));
  for (const auto &item : items) {
    const auto &mesh = *item.mesh;
    scene.camera.originScale = item.originScale;
    auto material = mesh.material;
    material.effect.x = time * scene.frequency;
    material.effect.y = fade;
    SDL_PushGPUVertexUniformData(command.get(), 0, &scene.camera,
                                 sizeof(scene.camera));
    SDL_PushGPUFragmentUniformData(command.get(), 0, &material,
                                   sizeof(material));
    const auto pipeline =
        mesh.blend == BgaMeshBlend::Screen ? scene.screen.get()
        : mesh.blend == BgaMeshBlend::Add  ? scene.additive.get()
                                           : scene.opaque.get();
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    const SDL_GPUBufferBinding vertices{mesh.vertices.get(), 0},
        indices{mesh.indices.get(), 0};
    SDL_BindGPUVertexBuffers(pass, 0, &vertices, 1);
    SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    const SDL_GPUTextureSamplerBinding texture{mesh.image.get(),
                                               scene.sampler.get()};
    SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
    SDL_DrawGPUIndexedPrimitives(pass, mesh.indexCount, 1, 0, 0, 0);
  }
  SDL_EndGPURenderPass(pass);
  // Submit before SDL_Renderer's queued UI samples this texture. Both use the
  // same device/queue; no CPU fence or framebuffer readback is needed.
  checked(SDL_SubmitGPUCommandBuffer(command.release()));
  renderer.drawTexture(scene.output, 0, 0,
                       static_cast<float>(renderer.logicalW()),
                       static_cast<float>(renderer.logicalH()));
}
} // namespace dnx
