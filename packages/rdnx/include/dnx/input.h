#pragma once

#include <optional>

#include <SDL3/SDL.h>

#include <dnx/game/input.h>

namespace dnx {
class Renderer;
std::optional<PointerFrame::Event> logicalPointer(const SDL_Event &event,
                                                  const Renderer &renderer);
} // namespace dnx
