#include "dnx/game/background.h"
#include "dnx/tests/test.h"
#include <SDL3/SDL.h>
#include <memory>

int testMain() {
  using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
  Surface surface(SDL_CreateSurface(1920, 1080, SDL_PIXELFORMAT_RGBA32),
                  SDL_DestroySurface);
  expect(surface != nullptr, SDL_GetError());
  std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(
      SDL_CreateSoftwareRenderer(surface.get()), SDL_DestroyRenderer);
  expect(renderer != nullptr, SDL_GetError());
  Surface image(SDL_CreateSurface(4, 4, SDL_PIXELFORMAT_RGBA32),
                SDL_DestroySurface);
  expect(image != nullptr, SDL_GetError());
  SDL_FillSurfaceRect(image.get(), nullptr,
                      SDL_MapSurfaceRGB(image.get(), 230, 50, 100));
  std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(
      SDL_CreateTextureFromSurface(renderer.get(), image.get()),
      SDL_DestroyTexture);
  expect(texture != nullptr, SDL_GetError());
  SDL_SetTextureAlphaMod(texture.get(), 80);
  SDL_SetTextureColorMod(texture.get(), 12, 34, 56);
  dnx::game::drawBackground(*renderer, {texture.get(), 4, 4}, 1);
  dnx::game::drawBackground(*renderer, {}, 1);
  SDL_FlushRenderer(renderer.get());
  Uint8 red, green, blue, alpha;
  for (int x : {0, 960, 1919}) {
    expect(SDL_ReadSurfacePixel(surface.get(), x, 1079, &red, &green, &blue,
                                &alpha) &&
               red == 230 && green == 50 && blue == 100,
           "Background covers the canvas");
  }
  SDL_GetTextureColorMod(texture.get(), &red, &green, &blue);
  SDL_GetTextureAlphaMod(texture.get(), &alpha);
  expect(red == 12 && green == 34 && blue == 56 && alpha == 80,
         "Borrowed texture retains its modulation");
  return 0;
}
