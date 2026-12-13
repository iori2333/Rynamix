#include <array>

#include <dnx/tests/test.h>
#include "backend/sdl3/backend.h"

int testMain() {
  using namespace dnx::render;
  expect(SDL_Init(SDL_INIT_VIDEO), "initialize window system");
  auto *window = SDL_CreateWindow("render test", 64, 64, SDL_WINDOW_HIDDEN);
  expect(window != nullptr, "create window");
  const auto id = SDL_GetWindowID(window);
  auto device = Device::open(id, "software", {64, 64});
  expect(device &&
             SDL_GetRenderer(window) == detail::Backend::get(*device).renderer,
         "device binds the requested window");
  auto &canvas = device->canvas();
  const Rect all{0, 0, 64, 64};
  const Color red{1, 0, 0, 1}, green{0, 1, 0, 1}, black{0, 0, 0, 1};
  auto white =
      device->upload({1, 1}, std::array<std::uint8_t, 4>{255, 255, 255, 255});
  const auto view = white.view();
  auto *native = detail::Backend::native(view);
  expect(native != nullptr, "uploaded texture");
  SDL_SetTextureColorMod(native, 12, 34, 56);
  SDL_SetTextureAlphaMod(native, 80);
  SDL_SetTextureBlendMode(native, SDL_BLENDMODE_ADD);
  canvas.clear(black);
  canvas.image(view, {0, 0, 1, 1}, all, red);
  Uint8 r, g, b, a;
  SDL_GetTextureColorMod(native, &r, &g, &b);
  SDL_GetTextureAlphaMod(native, &a);
  expect(r == 12 && g == 34 && b == 56 && a == 80,
         "Image restores the borrowed modulation");
  const std::array<Sprite, 2> batch{
      {{{32, 32}, {64, 64}, {.5f, .5f}, 0, red},
       {{32, 32}, {-32, 32}, {.5f, .5f}, 0, green}}};
  canvas.sprites(view, batch);
  SDL_BlendMode blend{};
  expect(SDL_GetTextureBlendMode(native, &blend) && blend == SDL_BLENDMODE_ADD,
         "Batch restores blend mode");

  device.reset();
  expect(!SDL_GetRenderer(window) && !detail::Backend::native(view),
         "teardown releases the renderer and invalidates its textures");
  SDL_DestroyWindow(window);
  expect(!Device::open(id, "software", {64, 64}), "reject a stale window ID");
  SDL_Quit();
  return 0;
}
