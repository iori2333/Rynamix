#include "dnx/render.h"
#include "dnx/render/sdl3.h"
#include "dnx/ui_widgets.h"
#include <cmath>

namespace dnx::ui {
void icon(ImDrawList &draw, Icon type, ImVec2 center, float radius,
          ImU32 color) {
  if (radius <= 0 || (color & IM_COL32_A_MASK) == 0) {
    return;
  }
  const auto &io = ImGui::GetIO();
  auto &cache = *static_cast<IconCache *>(io.UserData);
  const auto density =
      std::max(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
  const auto pixels = static_cast<int>(std::ceil(radius * 2 * density));
  const auto &texture = cache.get(type, pixels);
  const auto scale = radius / std::max(texture.w, texture.h);
  const auto x = texture.w * scale;
  const auto y = texture.h * scale;
  draw.AddImage(ImTextureRef{reinterpret_cast<ImTextureID>(
                    render::sdl3::texture(texture))},
                {center.x - x, center.y - y}, {center.x + x, center.y + y},
                {0, 0}, {1, 1}, color);
}
} // namespace dnx::ui
