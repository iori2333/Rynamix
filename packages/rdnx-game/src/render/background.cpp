#include "dnx/game/background.h"
#include "dnx/game/canvas.h"
#include <algorithm>

namespace dnx::game {
void drawBackground(render::Canvas &renderer,
                    const render::TextureView &texture, float opacity) {
  if (!texture.valid() || opacity <= 0) {
    return;
  }
  const float width = static_cast<float>(canvas::width);
  const float height = static_cast<float>(canvas::height);
  const float scale = std::max(width / texture.w, height / texture.h);
  const float sourceWidth = width / scale, sourceHeight = height / scale;
  const render::Rect source{(texture.w - sourceWidth) / 2,
                            (texture.h - sourceHeight) / 2, sourceWidth,
                            sourceHeight};
  const render::Rect target{0, 0, width, height};
  renderer.image(texture, source, target, {1, 1, 1, std::min(opacity, 1.f)});
}
} // namespace dnx::game
