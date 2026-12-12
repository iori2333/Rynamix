#pragma once

struct SDL_Renderer;
struct SDL_Texture;

namespace dnx::game {
struct TextureView {
  SDL_Texture *tex = nullptr;
  int w = 0, h = 0;
  bool valid() const { return tex && w > 0 && h > 0; }
};
void drawBackground(SDL_Renderer &renderer, TextureView texture, float opacity);
} // namespace dnx::game
