#include "dnx/game/background.h"
#include "dnx/game/canvas.h"
#include <SDL3/SDL.h>
#include <algorithm>

namespace dnx::game {
void drawBackground(SDL_Renderer &renderer, TextureView texture,
                    float opacity) {
  if (!texture.valid() || opacity <= 0) {
    return;
  }
  const float width = static_cast<float>(canvas::width);
  const float height = static_cast<float>(canvas::height);
  const float scale = std::max(width / texture.w, height / texture.h);
  const float sourceWidth = width / scale, sourceHeight = height / scale;
  const SDL_FRect source{(texture.w - sourceWidth) / 2,
                         (texture.h - sourceHeight) / 2, sourceWidth,
                         sourceHeight};
  const SDL_FRect target{0, 0, width, height};
  float red, green, blue, alpha;
  SDL_GetTextureColorModFloat(texture.tex, &red, &green, &blue);
  SDL_GetTextureAlphaModFloat(texture.tex, &alpha);
  SDL_SetTextureColorMod(texture.tex, 255, 255, 255);
  SDL_SetTextureAlphaMod(texture.tex,
                         static_cast<Uint8>(255 * std::min(opacity, 1.f)));
  SDL_RenderTexture(&renderer, texture.tex, &source, &target);
  SDL_SetTextureColorModFloat(texture.tex, red, green, blue);
  SDL_SetTextureAlphaModFloat(texture.tex, alpha);
}
} // namespace dnx::game
