#pragma once
#include "dnx/game/input.h"
#include <SDL3/SDL.h>

namespace dnx {
class Renderer;
class PointerInput : public PointerFrame {
public:
  bool processEvent(const SDL_Event &event, const Renderer &renderer);
};
} // namespace dnx
