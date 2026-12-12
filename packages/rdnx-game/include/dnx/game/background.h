#pragma once
#include "dnx/render/canvas.h"

namespace dnx::game {
void drawBackground(render::Canvas &canvas, const render::TextureView &texture,
                    float opacity);
} // namespace dnx::game
