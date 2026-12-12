#include "backend.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dnx::render {
namespace {
constexpr std::array quadIndices{0, 1, 2, 0, 2, 3};
class Blend {
public:
  Blend(SDL_Texture *texture, BlendMode mode) : texture_(texture) {
    SDL_GetTextureBlendMode(texture, &previous_);
    const auto desired = mode == BlendMode::Add ? SDL_BLENDMODE_ADD
                         : mode == BlendMode::Premultiplied
                             ? SDL_BLENDMODE_BLEND_PREMULTIPLIED
                             : SDL_BLENDMODE_BLEND;
    if (desired != previous_)
      SDL_SetTextureBlendMode(texture, desired);
    else
      texture_ = nullptr;
  }
  ~Blend() {
    if (texture_)
      SDL_SetTextureBlendMode(texture_, previous_);
  }

private:
  SDL_Texture *texture_;
  SDL_BlendMode previous_ = SDL_BLENDMODE_BLEND;
};
void expand(const Sprite &sprite, SDL_Vertex *dest) {
  const float angle = sprite.rotation * std::numbers::pi_v<float> / 180.f;
  const float cosine = std::cos(angle), sine = std::sin(angle);
  auto corner = [&](float u, float v) {
    float x = (u - sprite.pivot.x) * sprite.size.x;
    float y = (v - sprite.pivot.y) * sprite.size.y;
    return SDL_Vertex{
        {sprite.origin.x + x * cosine - y * sine,
         sprite.origin.y + x * sine + y * cosine},
        detail::color(sprite.tint),
        {sprite.uv.x + u * sprite.uv.w, sprite.uv.y + v * sprite.uv.h}};
  };
  dest[0] = corner(0, 0);
  dest[1] = corner(1, 0);
  dest[2] = corner(1, 1);
  dest[3] = corner(0, 1);
}
SDL_Vertex convert(const Vertex &v) {
  return {
      {v.position.x, v.position.y}, detail::color(v.color), {v.uv.x, v.uv.y}};
}
} // namespace

Viewport Canvas::viewport() const {
  SDL_FRect r{};
  SDL_GetRenderLogicalPresentationRect(backend_.renderer, &r);
  return {backend_.logical, {r.x, r.y, r.w, r.h}};
}
void Canvas::clear(Color c) {
  SDL_SetRenderDrawColorFloat(backend_.renderer, c.r, c.g, c.b, c.a);
  SDL_RenderClear(backend_.renderer);
}
void Canvas::fillRect(Rect rect, Color c) {
  SDL_SetRenderDrawColorFloat(backend_.renderer, c.r, c.g, c.b, c.a);
  const auto bounds = detail::rect(rect);
  SDL_RenderFillRect(backend_.renderer, &bounds);
}
void Canvas::gradient(Rect r, Color top, Color bottom) {
  const auto a = detail::color(top), b = detail::color(bottom);
  const SDL_Vertex vertices[4] = {{{r.x, r.y}, a, {}},
                                  {{r.x + r.w, r.y}, a, {}},
                                  {{r.x + r.w, r.y + r.h}, b, {}},
                                  {{r.x, r.y + r.h}, b, {}}};
  SDL_RenderGeometry(backend_.renderer, nullptr, vertices, 4,
                     quadIndices.data(), 6);
}
void Canvas::image(const TextureView &view, Rect source, Rect target,
                   Color tint) {
  auto *texture = detail::Backend::native(view, &backend_);
  if (!texture)
    return;
  const auto src = detail::rect(source), dst = detail::rect(target);
  SDL_FColor previous{};
  SDL_GetTextureColorModFloat(texture, &previous.r, &previous.g, &previous.b);
  SDL_GetTextureAlphaModFloat(texture, &previous.a);
  SDL_SetTextureColorModFloat(texture, tint.r, tint.g, tint.b);
  SDL_SetTextureAlphaModFloat(texture, tint.a);
  SDL_RenderTexture(backend_.renderer, texture, &src, &dst);
  SDL_SetTextureColorModFloat(texture, previous.r, previous.g, previous.b);
  SDL_SetTextureAlphaModFloat(texture, previous.a);
}
void Canvas::sprite(const TextureView &view, const Sprite &sprite,
                    BlendMode mode) {
  sprites(view, {&sprite, 1}, mode);
}
void Canvas::sprites(const TextureView &view, std::span<const Sprite> batch,
                     BlendMode mode) {
  auto *texture = detail::Backend::native(view, &backend_);
  if (!texture || batch.empty())
    return;
  Blend blend(texture, mode);
  auto &v = backend_.vertices;
  auto &idx = backend_.indices;
  while (!batch.empty()) {
    const int count =
        static_cast<int>(std::min<std::size_t>(batch.size(), 4096));
    v.resize(count * 4);
    for (int i = 0; i < count; ++i)
      expand(batch[i], v.data() + 4 * i);
    for (int i = static_cast<int>(idx.size() / 6); i < count; ++i)
      for (int j : quadIndices)
        idx.push_back(i * 4 + j);
    SDL_RenderGeometry(backend_.renderer, texture, v.data(), count * 4,
                       idx.data(), count * 6);
    batch = batch.subspan(count);
  }
}
void Canvas::mesh(const TextureView &view, std::span<const Vertex> vertices,
                  std::span<const int> indices, BlendMode mode) {
  auto *texture = detail::Backend::native(view, &backend_);
  if (!texture || vertices.empty() || indices.empty())
    return;
  Blend blend(texture, mode);
  auto &v = backend_.vertices;
  v.resize(vertices.size());
  std::ranges::transform(vertices, v.begin(), convert);
  SDL_RenderGeometry(backend_.renderer, texture, v.data(),
                     static_cast<int>(v.size()), indices.data(),
                     static_cast<int>(indices.size()));
}
void Canvas::quad(const TextureView &view, std::span<const Vertex, 4> vertices,
                  BlendMode mode, AddressMode address) {
  auto *texture = detail::Backend::native(view, &backend_);
  if (!texture)
    return;
  Blend blend(texture, mode);
  std::array<SDL_Vertex, 4> v;
  std::ranges::transform(vertices, v.begin(), convert);
  SDL_TextureAddressMode oldU{}, oldV{};
  SDL_GetRenderTextureAddressMode(backend_.renderer, &oldU, &oldV);
  const auto desired = address == AddressMode::Repeat
                           ? SDL_TEXTURE_ADDRESS_WRAP
                           : SDL_TEXTURE_ADDRESS_CLAMP;
  const bool changed = oldU != desired || oldV != desired;
  if (changed)
    SDL_SetRenderTextureAddressMode(backend_.renderer, desired, desired);
  // Software blits round origin and size separately. Separate triangles
  // round the shared endpoints consistently on fractional scales.
  const int count = backend_.software ? 3 : 6;
  for (int i = 0; i < 6; i += count)
    SDL_RenderGeometry(backend_.renderer, texture, v.data(), 4,
                       quadIndices.data() + i, count);
  if (changed)
    SDL_SetRenderTextureAddressMode(backend_.renderer, oldU, oldV);
}

Canvas::Clip::Clip(detail::Backend &backend, Rect bounds) : backend_(backend) {
  auto *r = backend_.renderer;
  enabled_ = SDL_RenderClipEnabled(r);
  SDL_Rect old{};
  SDL_GetRenderClipRect(r, &old);
  x_ = old.x;
  y_ = old.y;
  w_ = old.w;
  h_ = old.h;
  const int x = static_cast<int>(std::round(bounds.x)),
            y = static_cast<int>(std::round(bounds.y));
  SDL_Rect next{
      x, y, std::max(0, static_cast<int>(std::round(bounds.x + bounds.w)) - x),
      std::max(0, static_cast<int>(std::round(bounds.y + bounds.h)) - y)};
  if (enabled_) {
    SDL_Rect overlap{};
    SDL_GetRectIntersection(&old, &next, &overlap);
    next = overlap;
  }
  SDL_SetRenderClipRect(r, &next);
}
Canvas::Clip::~Clip() {
  const SDL_Rect old{x_, y_, w_, h_};
  SDL_SetRenderClipRect(backend_.renderer, enabled_ ? &old : nullptr);
}
} // namespace dnx::render
