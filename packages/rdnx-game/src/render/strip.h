#pragma once

#include <vector>

#include <dnx/game/geometry.h>
#include <dnx/render/canvas.h>

namespace dnx::game {
// Local X follows the strip. Positive Y points out of the playfield.
inline void appendStripPart(std::vector<render::Vertex> &out, NoteSide side,
                            Point origin, Point topLeft, Point bottomRight,
                            render::Color color,
                            render::Rect uv = {0, 0, 1, 1}) {
  const auto screen = [&](float x, float y) {
    if (side == NoteSide::Center) {
      return render::Point{origin.x + x, origin.y + y};
    }
    // Side strips run from bottom to top. Mirror only the horizontal axis.
    return render::Point{origin.x + (side == NoteSide::Left ? -y : y),
                         origin.y - x};
  };
  const auto [x0, y0] = topLeft;
  const auto [x1, y1] = bottomRight;
  out.push_back({screen(x0, y0), color, {uv.x, uv.y}});
  out.push_back({screen(x1, y0), color, {uv.x + uv.w, uv.y}});
  out.push_back({screen(x1, y1), color, {uv.x + uv.w, uv.y + uv.h}});
  out.push_back({screen(x0, y1), color, {uv.x, uv.y + uv.h}});
}

inline void
drawStripPart(render::Canvas &renderer, const render::TextureView &texture,
              NoteSide side, Point origin, Point topLeft, Point bottomRight,
              render::Color color, render::Rect uv = {0, 0, 1, 1},
              render::AddressMode address = render::AddressMode::Clamp) {
  const auto screen = [&](float x, float y) {
    if (side == NoteSide::Center) {
      return render::Point{origin.x + x, origin.y + y};
    }
    // Side strips run from bottom to top. Mirror only the horizontal axis.
    return render::Point{origin.x + (side == NoteSide::Left ? -y : y),
                         origin.y - x};
  };
  const auto [x0, y0] = topLeft;
  const auto [x1, y1] = bottomRight;
  const std::array<render::Vertex, 4> vertices{{
      {screen(x0, y0), color, {uv.x, uv.y}},
      {screen(x1, y0), color, {uv.x + uv.w, uv.y}},
      {screen(x1, y1), color, {uv.x + uv.w, uv.y + uv.h}},
      {screen(x0, y1), color, {uv.x, uv.y + uv.h}},
  }};

  renderer.quad(texture, vertices, render::BlendMode::Alpha, address);
}

} // namespace dnx::game
