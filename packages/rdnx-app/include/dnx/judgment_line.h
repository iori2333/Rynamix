#pragma once

#include <SDL3/SDL_pixels.h>
#include <array>

namespace dnx::judgment_line {

struct ColorStop {
  float position;
  SDL_FColor color;
};

inline constexpr SDL_FColor white{1, 1, 1, 1};

constexpr auto profile(float halfWidth, float opacity) {
  const SDL_FColor clear{.12f, .92f, 1, 0};
  const SDL_FColor glow{.12f, .92f, 1, opacity};
  const SDL_FColor soft{.12f, .92f, 1, opacity * .2f};
  return std::array{ColorStop{0, clear},
                    ColorStop{.16f, soft},
                    ColorStop{.5f - halfWidth - .025f, glow},
                    ColorStop{.5f - halfWidth, white},
                    ColorStop{.5f + halfWidth, white},
                    ColorStop{.5f + halfWidth + .025f, glow},
                    ColorStop{.84f, soft},
                    ColorStop{1, clear}};
}

inline constexpr float pianoHalfWidth = .085f;
inline constexpr auto piano = profile(pianoHalfWidth, .43f);
inline constexpr auto side = profile(.064f, .33f);

} // namespace dnx::judgment_line
