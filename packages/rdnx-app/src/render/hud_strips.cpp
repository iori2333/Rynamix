#include "dnx/hud_strips.h"
#include "dnx/gameplay_theme.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace dnx {
namespace {
ImageSurface stripSurface(int width, int height) {
  ImageSurface result(SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32));
  if (!result)
    throw std::runtime_error(SDL_GetError());
  return result;
}

// Copy straight RGBA without blending into the transparent canvas.
void place(SDL_Surface &target, SDL_Surface &source, int x, int y, int width,
           const SDL_Rect *crop = nullptr) {
  if (width <= 0)
    return;
  const SDL_Rect dest{x, y, width, source.h};
  if (!SDL_SetSurfaceBlendMode(&source, SDL_BLENDMODE_NONE) ||
      !SDL_BlitSurfaceScaled(&source, crop, &target, &dest,
                             SDL_SCALEMODE_LINEAR))
    throw std::runtime_error(SDL_GetError());
}

// SDL's normal blend into a transparent target leaves premultiplied RGB.
// The uploaded texture will be blended again, so keep straight alpha here.
Texture compose(Renderer &renderer, ImageSurface glow, ImageSurface core) {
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
      if (!front.a)
        continue;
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
  return renderer.createTexture(*glow);
}
} // namespace

JudgmentLine loadJudgmentLine(Renderer &renderer, const GameplayTheme &theme,
                              bool vertical, float length) {
  using Paths = std::array<std::string_view, 6>;
  constexpr Paths piano{"core.left", "core.body", "core.right",
                        "glow.left", "glow.body", "glow.right"};
  constexpr Paths side{"core.bottom", "core.body", "core.top",
                       "glow.bottom", "glow.body", "glow.top"};
  const int width = std::max(1, static_cast<int>(std::round(length)));
  return theme.buildGroup(
      vertical ? "layout.side" : "layout.piano", vertical ? side : piano,
      [&](const auto &images) {
        const auto &[start, body, end, glowStart, glowBody, glowEnd] = images;
        const int height = std::max(body->h, glowBody->h);
        const auto layer = [&](const ImageSurface &first,
                               const ImageSurface &middle,
                               const ImageSurface &last) {
          auto surface = stripSurface(width, height);
          const int y = (height - middle->h) / 2;
          const int left = std::min(first->w, width / 2);
          const int right = std::min(last->w, width / 2);
          place(*surface, *first, 0, y, left);
          place(*surface, *middle, left, y, width - left - right);
          place(*surface, *last, width - right, y, right);
          return surface;
        };
        return JudgmentLine{compose(renderer,
                                    layer(glowStart, glowBody, glowEnd),
                                    layer(start, body, end)),
                            body->h * .5f};
      });
}

ProgressStrip loadProgressStrip(Renderer &renderer,
                                const GameplayTheme &theme) {
  return theme.buildGroup<4>(
      "layout.progress", {"core.body", "core.head", "glow.body", "glow.head"},
      [&](const auto &images) {
        const auto &[body, head, glowBody, glowHead] = images;
        const int height = std::max(body->h, glowBody->h);
        const int bodyWidth = std::max(body->w, glowBody->w);
        const int headWidth = std::max(head->w, glowHead->w);
        const auto stretch = [&](const ImageSurface &strip) {
          auto surface = stripSurface(bodyWidth, height);
          place(*surface, *strip, 0, 0, bodyWidth);
          return surface;
        };
        const auto tip = [&](const ImageSurface &strip,
                             const ImageSurface &cap) {
          auto surface = stripSurface(headWidth, height);
          // Keep the two heads centered. The shorter head starts later,
          // so carry its body's last column up to that join.
          const int left = (headWidth - cap->w) / 2;
          const SDL_Rect edge{strip->w - 1, 0, 1, strip->h};
          place(*surface, *strip, 0, 0, left, &edge);
          place(*surface, *cap, left, 0, cap->w);
          return surface;
        };
        return ProgressStrip{
            compose(renderer, stretch(glowBody), stretch(body)),
            compose(renderer, tip(glowBody, glowHead), tip(body, head))};
      });
}
} // namespace dnx
