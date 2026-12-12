#include "dnx/render.h"
#include "dnx/render/sdl3.h"
#include "dnx/resources.h"
#include "dnx/ui_widgets.h"
#include <SDL3_image/SDL_image.h>
#include <bit>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace dnx::ui {
namespace {
constexpr std::array<std::string_view, static_cast<std::size_t>(Icon::Count)>
    iconFiles{"settings.svg",   "close.svg",      "back.svg",
              "forward.svg",    "retry.svg",      "replay.svg",
              "play.svg",       "pause.svg",      "sort.svg",
              "narrow.svg",     "mirror.svg",     "character.svg",
              "bleed.svg",      "accel.svg",      "auto.svg",
              "background.svg", "chevron-up.svg", "chevron-down.svg"};

struct IconCache {
  Renderer &renderer;
  std::array<std::unordered_map<int, Texture>, iconFiles.size()> textures;
};

Texture rasterize(Renderer &renderer, const ResourceId &id, int size) {
  auto stream = resources().open(id);
  const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
      IMG_LoadSizedSVG_IO(stream.get(), size, size), SDL_DestroySurface);
  if (!surface) {
    throw std::runtime_error(id.uri() + ": " + SDL_GetError());
  }
  return renderer.createTexture(*surface);
}
} // namespace

void loadIcons(Renderer &renderer) {
  ImGui::GetIO().UserData = new IconCache{renderer, {}};
}

void unloadIcons() {
  auto &data = ImGui::GetIO().UserData;
  delete static_cast<IconCache *>(data);
  data = nullptr;
}

void icon(ImDrawList &draw, Icon type, ImVec2 center, float radius,
          ImU32 color) {
  if (radius <= 0 || (color & IM_COL32_A_MASK) == 0) {
    return;
  }
  if (type == Icon::Rank) {
    const auto point = [&](float x, float y) {
      return ImVec2{center.x + x * radius, center.y + y * radius};
    };
    const float stroke = radius * .14f;
    draw.AddQuad(point(-.53f, -.72f), point(.53f, -.72f), point(.32f, .08f),
                 point(-.32f, .08f), color, stroke);
    draw.AddLine(point(-.53f, -.48f), point(-.90f, -.48f), color, stroke);
    draw.AddLine(point(-.90f, -.48f), point(-.72f, -.03f), color, stroke);
    draw.AddLine(point(-.72f, -.03f), point(-.32f, .08f), color, stroke);
    draw.AddLine(point(.53f, -.48f), point(.90f, -.48f), color, stroke);
    draw.AddLine(point(.90f, -.48f), point(.72f, -.03f), color, stroke);
    draw.AddLine(point(.72f, -.03f), point(.32f, .08f), color, stroke);
    draw.AddLine(point(0, .08f), point(0, .66f), color, stroke);
    draw.AddLine(point(-.43f, .66f), point(.43f, .66f), color, stroke);
    return;
  }
  const auto &io = ImGui::GetIO();
  auto &cache = *static_cast<IconCache *>(io.UserData);
  const auto index = static_cast<std::size_t>(type);
  const auto density =
      std::max(io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
  const auto pixels = static_cast<unsigned>(std::ceil(radius * 2 * density));
  const auto size = static_cast<int>(std::bit_ceil(pixels));
  auto &sizes = cache.textures[index];
  auto entry = sizes.find(size);
  if (entry == sizes.end()) {
    const auto id = gameAssets / "images/icons" / iconFiles[index];
    entry = sizes.emplace(size, rasterize(cache.renderer, id, size)).first;
  }
  const auto &texture = entry->second;
  const auto scale = radius / std::max(texture.w, texture.h);
  const auto x = texture.w * scale;
  const auto y = texture.h * scale;
  draw.AddImage(ImTextureRef{reinterpret_cast<ImTextureID>(
                    render::sdl3::texture(texture))},
                {center.x - x, center.y - y}, {center.x + x, center.y + y},
                {0, 0}, {1, 1}, color);
}
} // namespace dnx::ui
