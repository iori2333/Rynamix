#include "dnx/render.h"

#include "dnx/print.h"

#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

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
  software_ = driverName() == "software";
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

void Renderer::drawStripPart(const Texture &texture, NoteSide side,
                             Point origin, Point topLeft, Point bottomRight,
                             SDL_FColor color, SDL_FRect uv) {
  const float scale = lh_ / 1080.f;
  const auto screen = [&](float x, float y) {
    Point p = side == NoteSide::Center ? Point{origin.x + x, origin.y + y}
                                       : Point{origin.x - y, origin.y + x};
    if (side == NoteSide::Left)
      p.x = -p.x;
    return SDL_FPoint{(960.f + p.x) * scale, (540.f - p.y) * scale};
  };
  const auto [x0, y0] = topLeft;
  const auto [x1, y1] = bottomRight;
  const std::array<SDL_Vertex, 4> vertices{{
      {screen(x0, y0), color, {uv.x, uv.y}},
      {screen(x1, y0), color, {uv.x + uv.w, uv.y}},
      {screen(x1, y1), color, {uv.x + uv.w, uv.y + uv.h}},
      {screen(x0, y1), color, {uv.x, uv.y + uv.h}},
  }};
  constexpr std::array indices{0, 1, 2, 0, 2, 3};
  // SDL software combines two triangles into a blit, rounding the origin
  // and size separately. Keep triangles separate so the scaled endpoints
  // match at shared edges, including on fractional letterbox scales.
  if (software_) {
    SDL_RenderGeometry(ren_, texture.tex, vertices.data(), vertices.size(),
                       indices.data(), 3);
    SDL_RenderGeometry(ren_, texture.tex, vertices.data(), vertices.size(),
                       indices.data() + 3, 3);
  } else {
    SDL_RenderGeometry(ren_, texture.tex, vertices.data(), vertices.size(),
                       indices.data(), indices.size());
  }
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

ImageSurface decodeImage(const ResourceId &file) {
  auto stream = resources().open(file);
  ImageSurface surface(IMG_Load_IO(stream.get(), false));
  if (!surface) {
    throw std::runtime_error(file.uri() + ": " + SDL_GetError());
  }
  return surface;
}

Texture Renderer::createImage(const ResourceId &file) {
  const auto surface = decodeImage(file);
  return createTexture(*surface);
}

Texture Renderer::createTexture(SDL_Surface &surface) {
  Texture texture;
  texture.tex = SDL_CreateTextureFromSurface(ren_, &surface);
  if (!texture.valid()) {
    throw std::runtime_error(SDL_GetError());
  }
  texture.w = surface.w;
  texture.h = surface.h;
  SDL_SetTextureBlendMode(texture.tex, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(texture.tex, SDL_SCALEMODE_LINEAR);
  return texture;
}

} // namespace dnx
