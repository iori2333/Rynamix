#pragma once
#include "dnx/game/input.h"
#include <SDL3/SDL.h>
#include <optional>

namespace dnx {
class Renderer;
std::optional<PointerFrame::Event> logicalPointer(const SDL_Event &event,
                                                  const Renderer &renderer);
} // namespace dnx
