#include <stdexcept>

#include <SDL3_image/SDL_image.h>

#include <dnx/render/image.h>
#include "backend.h"

namespace dnx::render {
namespace {
using Stream = std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)>;

Stream open(std::span<const std::uint8_t> bytes) {
  Stream stream(SDL_IOFromConstMem(bytes.data(), bytes.size()), SDL_CloseIO);
  if (!stream) {
    throw std::runtime_error(SDL_GetError());
  }
  return stream;
}
} // namespace

struct Image::Surface {
  explicit Surface(SDL_Surface *image) : value(image, SDL_DestroySurface) {
    if (!image) {
      throw std::runtime_error(SDL_GetError());
    }
  }

  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> value;
};

Image::Image() = default;
Image::Image(std::unique_ptr<Surface> surface) : surface_(std::move(surface)) {}
Image::~Image() = default;
Image::Image(Image &&) noexcept = default;
Image &Image::operator=(Image &&) noexcept = default;
int Image::width() const { return surface_ ? surface_->value->w : 0; }
int Image::height() const { return surface_ ? surface_->value->h : 0; }

Image::VerticalMargins Image::translucentVerticalMargins() const {
  if (!surface_) {
    return {};
  }
  auto *surface = surface_->value.get();
  if (surface->w <= 0 || surface->h <= 0) {
    return {};
  }
  const auto rowOpaque = [&](int y) {
    for (int x = 0; x < surface->w; ++x) {
      Uint8 r = 0, g = 0, b = 0, a = 0;
      if (!SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a) || a < 255) {
        return false;
      }
    }
    return true;
  };
  int top = -1;
  for (int y = 0; y < surface->h; ++y) {
    if (rowOpaque(y)) {
      top = y;
      break;
    }
  }
  if (top < 0) {
    return {};
  }
  int bottom = top;
  for (int y = surface->h - 1; y >= top; --y) {
    if (rowOpaque(y)) {
      bottom = y;
      break;
    }
  }
  return {top, surface->h - 1 - bottom};
}

Image Image::decode(std::span<const std::uint8_t> bytes) {
  auto stream = open(bytes);
  return Image(std::make_unique<Surface>(IMG_Load_IO(stream.get(), false)));
}

Image Image::png(std::span<const std::uint8_t> bytes, int maxSide) {
  auto stream = open(bytes);
  // Bound allocations before asking SDL_image to decode an external texture.
  Uint32 length, chunk, width, height;
  if (maxSide <= 0 || !IMG_isPNG(stream.get()) ||
      SDL_SeekIO(stream.get(), 8, SDL_IO_SEEK_SET) < 0 ||
      !SDL_ReadU32BE(stream.get(), &length) || length != 13 ||
      !SDL_ReadU32BE(stream.get(), &chunk) || chunk != 0x49484452 ||
      !SDL_ReadU32BE(stream.get(), &width) || !width ||
      width > static_cast<Uint32>(maxSide) ||
      !SDL_ReadU32BE(stream.get(), &height) || !height ||
      height > static_cast<Uint32>(maxSide)) {
    throw std::invalid_argument("Invalid PNG or dimensions");
  }
  if (SDL_SeekIO(stream.get(), 0, SDL_IO_SEEK_SET) < 0) {
    throw std::runtime_error(SDL_GetError());
  }
  return Image(std::make_unique<Surface>(IMG_LoadPNG_IO(stream.get())));
}

Image Image::svg(std::span<const std::uint8_t> bytes, Size size) {
  auto stream = open(bytes);
  return Image(std::make_unique<Surface>(
      IMG_LoadSizedSVG_IO(stream.get(), size.width, size.height)));
}

Image Image::blank(Size size) {
  return Image(std::make_unique<Surface>(
      SDL_CreateSurface(size.width, size.height, SDL_PIXELFORMAT_RGBA32)));
}

Image Image::scaled(Size size) const {
  if (!surface_) {
    throw std::invalid_argument("Empty image");
  }
  return Image(std::make_unique<Surface>(SDL_ScaleSurface(
      surface_->value.get(), size.width, size.height, SDL_SCALEMODE_LINEAR)));
}

void Image::blit(const Image &source, int x, int y, int width, int sourceX,
                 int sourceWidth) {
  if (width <= 0) {
    return;
  }
  if (!surface_ || !source) {
    throw std::invalid_argument("Empty image");
  }
  auto *src = source.surface_->value.get();
  const SDL_Rect crop{sourceX, 0, sourceWidth ? sourceWidth : src->w - sourceX,
                      src->h};
  const SDL_Rect dest{x, y, width, src->h};
  if (!SDL_SetSurfaceBlendMode(src, SDL_BLENDMODE_NONE) ||
      !SDL_BlitSurfaceScaled(src, &crop, surface_->value.get(), &dest,
                             SDL_SCALEMODE_LINEAR)) {
    throw std::runtime_error(SDL_GetError());
  }
}

void Image::overlay(const Image &foreground) {
  if (!surface_ || !foreground || width() != foreground.width() ||
      height() != foreground.height() ||
      surface_->value->format != SDL_PIXELFORMAT_RGBA32 ||
      foreground.surface_->value->format != SDL_PIXELFORMAT_RGBA32) {
    throw std::invalid_argument("Mismatched RGBA canvases");
  }

  auto *glow = surface_->value.get();
  auto *core = foreground.surface_->value.get();

  for (int y = 0; y < glow->h; ++y) {
    auto row = [y](SDL_Surface &surface) {
      return reinterpret_cast<SDL_Color *>(
          static_cast<Uint8 *>(surface.pixels) + y * surface.pitch);
    };
    auto *dst = row(*glow);
    const auto *src = row(*core);
    for (int x = 0; x < glow->w; ++x) {
      const auto &front = src[x];
      auto &back = dst[x];
      if (!front.a) {
        continue;
      }
      if (front.a == 255 || !back.a) {
        back = front;
        continue;
      }
      const int a = front.a * 255;
      const int b = back.a * (255 - front.a);
      const int sum = a + b;
      const auto mix = [&](int f, int g) {
        return static_cast<Uint8>((f * a + g * b + sum / 2) / sum);
      };
      back = {mix(front.r, back.r), mix(front.g, back.g), mix(front.b, back.b),
              static_cast<Uint8>((sum + 127) / 255)};
    }
  }
}

Texture Device::uploadOverlay(Image background, const Image &foreground) {
  background.overlay(foreground);
  return upload(background);
}

Texture Device::upload(const Image &image) {
  if (!image) {
    throw std::invalid_argument("Empty image");
  }
  auto *texture = SDL_CreateTextureFromSurface(backend_->renderer,
                                               image.surface_->value.get());
  if (!texture) {
    throw std::runtime_error(SDL_GetError());
  }
  SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
  return detail::Backend::adopt(*this, texture);
}

} // namespace dnx::render
