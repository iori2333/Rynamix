#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "backend.h"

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
    if (desired != previous_) {
      SDL_SetTextureBlendMode(texture, desired);
    } else {
      texture_ = nullptr;
    }
  }

  ~Blend() {
    if (texture_) {
      SDL_SetTextureBlendMode(texture_, previous_);
    }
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

Viewport presentation(const detail::Backend &backend) {
  SDL_FRect r{};
  SDL_GetRenderLogicalPresentationRect(backend.renderer, &r);
  return {backend.logical, {r.x, r.y, r.w, r.h}};
}

// SDL applies the integer viewport offset to every primitive. Subtract it
// after resolving the absolute edges shared by UI fills and clips.
SDL_FRect alignedRect(const detail::Backend &backend, Rect rect, bool clip) {
  const auto view = presentation(backend);

  if (!view.valid()) {
    return {};
  }

  auto pixels = view.pixelBounds(rect);
  pixels.x -= std::floor(view.bounds.x);
  pixels.y -= std::floor(view.bounds.y);
  const float sx = view.bounds.w / view.logical.width;
  const float sy = view.bounds.h / view.logical.height;

  if (clip) {
    // SDL floors clip starts and rounds sizes up. Start at the first
    // pixel center and end at the exclusive edge.
    return {(pixels.x + .5f) / sx, (pixels.y + .5f) / sy,
            std::max(0.f, pixels.w - .5f) / sx,
            std::max(0.f, pixels.h - .5f) / sy};
  }

  const auto logical = [&](float value, float scale) {
    const float result = value / scale;
    // The software renderer truncates each value after scaling it back.
    if (backend.software && std::abs(result * scale) < std::abs(value)) {
      return std::nextafter(result, result * 2);
    }
    return result;
  };
  return {logical(pixels.x, sx), logical(pixels.y, sy), logical(pixels.w, sx),
          logical(pixels.h, sy)};
}
} // namespace

Viewport Canvas::viewport() const { return presentation(backend_); }

void Canvas::clear(Color c) {
  SDL_SetRenderDrawColorFloat(backend_.renderer, c.r, c.g, c.b, c.a);
  SDL_RenderClear(backend_.renderer);
}

void Canvas::clear(Rect rect, Color c) {
  SDL_BlendMode previous = SDL_BLENDMODE_BLEND;
  SDL_GetRenderDrawBlendMode(backend_.renderer, &previous);
  SDL_SetRenderDrawBlendMode(backend_.renderer, SDL_BLENDMODE_NONE);
  fillRect(rect, c);
  SDL_SetRenderDrawBlendMode(backend_.renderer, previous);
}

void Canvas::fillRect(Rect rect, Color c) {
  SDL_SetRenderDrawColorFloat(backend_.renderer, c.r, c.g, c.b, c.a);
  const auto bounds = alignedRect(backend_, rect, false);
  SDL_RenderFillRect(backend_.renderer, &bounds);
}

void Canvas::gradient(Rect r, Color top, Color bottom) {
  gradient(r, top, top, bottom, bottom);
}

void Canvas::gradient(Rect r, Color tl, Color tr, Color br, Color bl) {
  const SDL_Vertex vertices[4] = {
      {{r.x, r.y}, detail::color(tl), {}},
      {{r.x + r.w, r.y}, detail::color(tr), {}},
      {{r.x + r.w, r.y + r.h}, detail::color(br), {}},
      {{r.x, r.y + r.h}, detail::color(bl), {}}};
  SDL_RenderGeometry(backend_.renderer, nullptr, vertices, 4,
                     quadIndices.data(), 6);
}

void Canvas::image(const TextureView &view, Rect source, Rect target,
                   Color tint) {
  auto *texture = detail::Backend::native(view, &backend_);
  if (!texture) {
    return;
  }
  const auto src = detail::rect(source), dst = detail::rect(target);
  SDL_FColor previous{};
  SDL_GetTextureColorModFloat(texture, &previous.r, &previous.g, &previous.b);
  SDL_GetTextureAlphaModFloat(texture, &previous.a);
  const bool colorChanged =
      previous.r != tint.r || previous.g != tint.g || previous.b != tint.b;
  const bool alphaChanged = previous.a != tint.a;
  if (colorChanged) {
    SDL_SetTextureColorModFloat(texture, tint.r, tint.g, tint.b);
  }
  if (alphaChanged) {
    SDL_SetTextureAlphaModFloat(texture, tint.a);
  }
  SDL_RenderTexture(backend_.renderer, texture, &src, &dst);
  if (colorChanged) {
    SDL_SetTextureColorModFloat(texture, previous.r, previous.g, previous.b);
  }
  if (alphaChanged) {
    SDL_SetTextureAlphaModFloat(texture, previous.a);
  }
}

void Canvas::sprite(const TextureView &view, const Sprite &sprite,
                    BlendMode mode) {
  sprites(view, {&sprite, 1}, mode);
}

void Canvas::sprites(const TextureView &view, std::span<const Sprite> batch,
                     BlendMode mode) {
  auto *texture = detail::Backend::native(view, &backend_);

  if (!texture || batch.empty()) {
    return;
  }

  Blend blend(texture, mode);
  auto &v = backend_.vertices;
  auto &idx = backend_.indices;

  while (!batch.empty()) {
    const int count =
        static_cast<int>(std::min<std::size_t>(batch.size(), 4096));
    v.resize(count * 4);

    for (int i = 0; i < count; ++i) {
      expand(batch[i], v.data() + 4 * i);
    }

    for (int i = static_cast<int>(idx.size() / 6); i < count; ++i) {
      for (int j : quadIndices) {
        idx.push_back(i * 4 + j);
      }
    }

    SDL_RenderGeometry(backend_.renderer, texture, v.data(), count * 4,
                       idx.data(), count * 6);
    batch = batch.subspan(count);
  }
}

void Canvas::triangles(std::span<const Vertex> vertices,
                       std::span<const int> indices) {
  if (vertices.empty() || indices.empty()) {
    return;
  }
  auto &v = backend_.vertices;
  v.resize(vertices.size());
  std::ranges::transform(vertices, v.begin(), convert);
  SDL_RenderGeometry(backend_.renderer, nullptr, v.data(),
                     static_cast<int>(v.size()), indices.data(),
                     static_cast<int>(indices.size()));
}

void Canvas::mesh(const TextureView &view, std::span<const Vertex> vertices,
                  std::span<const int> indices, BlendMode mode) {
  auto *texture = detail::Backend::native(view, &backend_);
  if (!texture || vertices.empty() || indices.empty()) {
    return;
  }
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
  quads(view, vertices, mode, address);
}

void Canvas::quads(const TextureView &view, std::span<const Vertex> vertices,
                   BlendMode mode, AddressMode address) {
  auto *texture = detail::Backend::native(view, &backend_);

  if (!texture || vertices.size() < 4 || vertices.size() % 4 != 0) {
    return;
  }

  Blend blend(texture, mode);
  SDL_TextureAddressMode oldU{}, oldV{};
  SDL_GetRenderTextureAddressMode(backend_.renderer, &oldU, &oldV);
  const auto desired = address == AddressMode::Repeat
                           ? SDL_TEXTURE_ADDRESS_WRAP
                           : SDL_TEXTURE_ADDRESS_CLAMP;
  const bool changed = oldU != desired || oldV != desired;

  if (changed) {
    SDL_SetRenderTextureAddressMode(backend_.renderer, desired, desired);
  }

  auto &v = backend_.vertices;
  auto &idx = backend_.indices;
  const std::size_t totalQuads = vertices.size() / 4;

  if (backend_.software) {
    // Software blits round origin and size separately. Separate triangles
    // round the shared endpoints consistently on fractional scales.
    std::array<SDL_Vertex, 4> single;
    for (std::size_t q = 0; q < totalQuads; ++q) {
      std::ranges::transform(vertices.subspan(q * 4, 4), single.begin(),
                             convert);
      for (int i = 0; i < 6; i += 3) {
        SDL_RenderGeometry(backend_.renderer, texture, single.data(), 4,
                           quadIndices.data() + i, 3);
      }
    }
  } else {
    std::size_t offset = 0;
    while (offset < totalQuads) {
      const int count =
          static_cast<int>(std::min<std::size_t>(totalQuads - offset, 4096));
      v.resize(count * 4);
      std::ranges::transform(vertices.subspan(offset * 4, count * 4), v.begin(),
                             convert);
      for (int i = static_cast<int>(idx.size() / 6); i < count; ++i) {
        for (int j : quadIndices) {
          idx.push_back(i * 4 + j);
        }
      }
      SDL_RenderGeometry(backend_.renderer, texture, v.data(), count * 4,
                         idx.data(), count * 6);
      offset += static_cast<std::size_t>(count);
    }
  }

  if (changed) {
    SDL_SetRenderTextureAddressMode(backend_.renderer, oldU, oldV);
  }
}

Canvas::Clip::Clip(detail::Backend &backend, Rect bounds) : backend_(backend) {
  auto *r = backend_.renderer;
  enabled_ = SDL_RenderClipEnabled(r);
  SDL_FRect old{};
  SDL_GetRenderClipRectFloat(r, &old);
  previous_ = {old.x, old.y, old.w, old.h};
  auto next = alignedRect(backend_, bounds, true);
  if (enabled_) {
    SDL_FRect overlap{};
    SDL_GetRectIntersectionFloat(&old, &next, &overlap);
    next = overlap;
  }
  SDL_SetRenderClipRectFloat(r, &next);
}

Canvas::Clip::~Clip() {
  const auto old = detail::rect(previous_);
  SDL_SetRenderClipRectFloat(backend_.renderer, enabled_ ? &old : nullptr);
}
} // namespace dnx::render
