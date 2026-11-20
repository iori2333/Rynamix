#include "dnx/render.h"

#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/print.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace dnx {

Texture::~Texture() {
  if (tex && owns) {
    SDL_DestroyTexture(tex);
  }
}
Texture::Texture(Texture &&o) noexcept
    : tex(o.tex), w(o.w), h(o.h), owns(o.owns) {
  o.tex = nullptr;
  o.w = 0;
  o.h = 0;
  o.owns = false;
}
Texture &Texture::operator=(Texture &&o) noexcept {
  if (this != &o) {
    if (tex && owns) {
      SDL_DestroyTexture(tex);
    }
    tex = o.tex;
    w = o.w;
    h = o.h;
    owns = o.owns;
    o.tex = nullptr;
    o.w = 0;
    o.h = 0;
    o.owns = false;
  }
  return *this;
}

bool Renderer::init(SDL_Window *win, int w, int h,
                    const std::string &requestedDriver) {
  win_ = win;
  lw_ = w;
  lh_ = h;
  if (requestedDriver != "auto") {
    ren_ = SDL_CreateRenderer(win, requestedDriver.c_str());
  } else if (!SDL_GetHint(SDL_HINT_RENDER_DRIVER)) {
    // Share the GPU device with 3D backgrounds when SDL has no driver
    // override. The fallback below keeps the original auto-selection path.
    const auto props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_RENDERER_CREATE_NAME_STRING, "gpu");
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, win);
    SDL_SetBooleanProperty(
        props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_DXIL_BOOLEAN, true);
    SDL_SetBooleanProperty(
        props, SDL_PROP_RENDERER_CREATE_GPU_SHADERS_SPIRV_BOOLEAN, true);
    ren_ = SDL_CreateRendererWithProperties(props);
    SDL_DestroyProperties(props);
  } else {
    ren_ = SDL_CreateRenderer(win, nullptr);
  }
  if (!ren_) {
    if (SDL_GetHint(SDL_HINT_RENDER_DRIVER)) {
      SDL_ResetHint(SDL_HINT_RENDER_DRIVER);
    }
    ren_ = SDL_CreateRenderer(win, nullptr);
  }
  if (!ren_) {
    dnx::println(stderr, "SDL_CreateRenderer: {}", SDL_GetError());
    return false;
  }
  SDL_GetRenderOutputSize(ren_, &pw_, &ph_);
  SDL_SetRenderLogicalPresentation(ren_, lw_, lh_,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
  SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);
  return true;
}

std::vector<std::string> Renderer::availableDrivers() {
  std::vector<std::string> drivers;
  const int count = SDL_GetNumRenderDrivers();
  drivers.reserve(static_cast<std::size_t>(std::max(0, count)));
  for (int i = 0; i < count; ++i) {
    if (const char *driver = SDL_GetRenderDriver(i)) {
      drivers.emplace_back(driver);
    }
  }
  return drivers;
}

std::string Renderer::driverName() const {
  const char *name = SDL_GetRendererName(ren_);
  return name ? name : std::string{};
}

void Renderer::shutdown() {
  for (auto &kv : cache_) {
    if (kv.second.tex) {
      SDL_DestroyTexture(kv.second.tex);
    }
  }
  cache_.clear();
  if (ren_) {
    SDL_DestroyRenderer(ren_);
    ren_ = nullptr;
  }
  if (win_) {
    SDL_DestroyWindow(win_);
    win_ = nullptr;
  }
}

void Renderer::beginFrame(Color c) {
  int width, height;
  if (SDL_GetRenderOutputSize(ren_, &width, &height) && width > 0 &&
      height > 0 && (width != pw_ || height != ph_)) {
    // SDL's GPU renderer recreates its backbuffer during present. Do that
    // before recording a frame with the new viewport dimensions.
    if (SDL_GetGPURendererDevice(ren_)) {
      SDL_RenderPresent(ren_);
    }
    pw_ = width;
    ph_ = height;
  }
  SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
  SDL_RenderClear(ren_);
}

void Renderer::endFrame() { SDL_RenderPresent(ren_); }

void Renderer::drawTexture(const Texture &t, float x, float y, float w, float h,
                           Color tint) {
  if (!t.valid()) {
    return;
  }
  SDL_FRect src{0, 0, static_cast<float>(t.w), static_cast<float>(t.h)};
  SDL_FRect dst{x, y, w, h};
  SDL_SetTextureColorMod(t.tex, tint.r, tint.g, tint.b);
  SDL_SetTextureAlphaMod(t.tex, tint.a);
  SDL_RenderTexture(ren_, t.tex, &src, &dst);
}

void Renderer::drawWorldTexture(const Texture &texture, Point origin,
                                Point size, Point pivot, float rotation,
                                SDL_FColor color, SDL_FRect uv) {
  const float angle = rotation * std::numbers::pi_v<float> / 180.f;
  const float cosine = std::cos(angle), sine = std::sin(angle);
  const float scale = static_cast<float>(lh_) / 1080.f;
  auto screen = [&](float x, float y) {
    x = (x - pivot.x) * size.x;
    y = (y - pivot.y) * size.y;
    return SDL_FPoint{(origin.x + x * cosine - y * sine + 960.f) * scale,
                      (540.f - origin.y - x * sine - y * cosine) * scale};
  };
  const std::array<SDL_Vertex, 4> vertices{
      {{screen(0, 1), color, {uv.x, uv.y}},
       {screen(1, 1), color, {uv.x + uv.w, uv.y}},
       {screen(1, 0), color, {uv.x + uv.w, uv.y + uv.h}},
       {screen(0, 0), color, {uv.x, uv.y + uv.h}}}};
  constexpr std::array indices{0, 1, 2, 0, 2, 3};
  SDL_RenderGeometry(ren_, texture.tex, vertices.data(), vertices.size(),
                     indices.data(), indices.size());
}

void Renderer::drawWorldGeometry(const Texture &texture,
                                 std::span<const Point> positions,
                                 std::span<const Point> uv,
                                 std::span<const int> indices,
                                 SDL_FColor color) {
  const float scale = static_cast<float>(lh_) / 1080.f;
  std::vector<SDL_Vertex> vertices;
  vertices.reserve(positions.size());
  for (std::size_t i = 0; i < positions.size(); ++i) {
    vertices.push_back(
        {{(positions[i].x + 960) * scale, (540 - positions[i].y) * scale},
         color,
         {uv[i].x, uv[i].y}});
  }
  SDL_RenderGeometry(ren_, texture.tex, vertices.data(),
                     static_cast<int>(vertices.size()), indices.data(),
                     static_cast<int>(indices.size()));
}

void Renderer::fillRect(float x, float y, float w, float h, Color c) {
  SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, c.a);
  SDL_FRect r{x, y, w, h};
  SDL_RenderFillRect(ren_, &r);
}

bool Renderer::saveScreenshot(const std::string &path) {
  int w = 0, h = 0;
  if (!SDL_GetRenderOutputSize(ren_, &w, &h) || w <= 0 || h <= 0) {
    return false;
  }

  // The renderer's backbuffer is the real pixel grid, which may differ from the
  // logical 1280x720 when the window has been resized or letterboxed.
  SDL_SetRenderLogicalPresentation(ren_, 0, 0,
                                   SDL_LOGICAL_PRESENTATION_DISABLED);
  SDL_Surface *surf = SDL_RenderReadPixels(ren_, nullptr);
  SDL_SetRenderLogicalPresentation(ren_, lw_, lh_,
                                   SDL_LOGICAL_PRESENTATION_LETTERBOX);
  if (!surf) {
    dnx::println(stderr, "SDL_RenderReadPixels: {}", SDL_GetError());
    return false;
  }

  SDL_Surface *rgba = SDL_ConvertSurface(surf, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(surf);
  if (!rgba) {
    return false;
  }

  int pngSize = 0;
  const std::unique_ptr<unsigned char, decltype(&std::free)> png(
      stbi_write_png_to_mem(static_cast<const unsigned char *>(rgba->pixels),
                            rgba->pitch, rgba->w, rgba->h, 4, &pngSize),
      std::free);
  SDL_DestroySurface(rgba);
  if (!png) {
    return false;
  }
  platform::writeFile(pathFromUtf8(path),
                      {png.get(), static_cast<std::size_t>(pngSize)});
  return true;
}

Texture Renderer::loadImage(const ResourceId &file) {
  // Cache identity is the resource URI, independent of its mounted source.
  const std::string key = file.uri();
  auto it = cache_.find(key);
  if (it != cache_.end()) {
    // Non-owning alias into the cache; the renderer destroys it at shutdown.
    Texture out;
    out.tex = it->second.tex;
    out.w = it->second.w;
    out.h = it->second.h;
    out.owns = false;
    return out;
  }

  auto texture = createImage(file);
  cache_[key] = {texture.tex, texture.w, texture.h};
  texture.owns = false;
  return texture;
}

Texture Renderer::createImage(const ResourceId &file) {
  const auto bytes = resources().read(file);
  Texture texture;
  int channels = 0;
  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
      stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()),
                            static_cast<int>(bytes.size()), &texture.w,
                            &texture.h, &channels, 4),
      stbi_image_free);
  if (!pixels) {
    throw std::runtime_error(file.uri() + ": " + stbi_failure_reason());
  }
  texture.tex =
      SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                        texture.w, texture.h);
  if (!texture.tex) {
    throw std::runtime_error(SDL_GetError());
  }
  SDL_UpdateTexture(texture.tex, nullptr, pixels.get(), texture.w * 4);
  SDL_SetTextureBlendMode(texture.tex, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(texture.tex, SDL_SCALEMODE_LINEAR);
  return texture;
}

} // namespace dnx
