#pragma once
#include "dnx/render/canvas.h"

namespace dnx::game {
struct BackgroundFrame {
  render::TextureView previous, cover, video;
};
void drawBackground(render::Canvas &canvas, const BackgroundFrame &frame,
                    float blend, float shade);
} // namespace dnx::game
