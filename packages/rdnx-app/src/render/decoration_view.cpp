#include "dnx/decoration_view.h"
#include "dnx/print.h"
#include "dnx/render/sdl3.h"
#include <algorithm>

namespace dnx {
namespace {
void drawSprite(ImDrawList &draw, const Texture &texture,
                const DecorationQuad *quad, ImVec2 anchor, float scale,
                ImU32 tint) {
  const DecorationQuad centered{
      -texture.w / 2.f, -texture.h / 2.f, float(texture.w), 0, 0,
      float(texture.h)};
  const auto [x, y, ux, uy, vx, vy] = quad ? *quad : centered;
  const auto point = [&](float localX, float localY) {
    return ImVec2{anchor.x + localX * scale, anchor.y + localY * scale};
  };
  draw.AddImageQuad(ImTextureRef{reinterpret_cast<ImTextureID>(
                        render::sdl3::texture(texture))},
                    point(x, y), point(x + ux, y + uy),
                    point(x + ux + vx, y + uy + vy), point(x + vx, y + vy),
                    {0, 0}, {1, 0}, {1, 1}, {0, 1}, tint);
}
} // namespace

Texture loadDecorationTexture(Renderer &renderer, const ResourceId &image) {
  if (!image.empty()) {
    try {
      return renderer.createImage(image);
    } catch (const std::exception &error) {
      dnx::println(stderr, "装扮图片 {}: {}", image.uri(), error.what());
    }
  }
  return {};
}

void DecorationView::select(const DecorationCatalog &catalog,
                            const DecorationSelection &selection) {
  for (const auto slot : decorationSlots) {
    const auto index = slotIndex(slot);
    const auto *entry =
        selectedDecoration(catalog[index], selection.paths[index]);
    auto &part = parts_[index];
    if (entry == part.entry) {
      continue;
    }
    part = {};
    part.entry = entry;
    if (entry) {
      try {
        part.animation = std::make_unique<DecorationAnimation>();
        part.animation->load(*entry);
      } catch (const std::exception &error) {
        dnx::println(stderr, "装扮 {}: {}", entry->descriptor.uri(),
                     error.what());
        part.animation.reset();
      }
    }
  }
}

bool DecorationView::empty() const {
  return std::ranges::none_of(parts_,
                              [](const auto &part) { return part.entry; });
}

void DecorationView::draw(ImDrawList &draw, Renderer &renderer, ImVec2 origin,
                          float scale, double seconds, float characterRate,
                          bool moving, bool edge) {
  const auto &character = parts_[slotIndex(DecorationSlot::Character)];
  const auto anchors = character.animation ? character.animation->anchors()
                                           : DecorationAnchors{};
  auto foreground = anchors.background;
  foreground[2] *= -1;
  struct Placement {
    DecorationSlot slot;
    std::array<float, 3> position;
  };
  std::array placements{
      Placement{DecorationSlot::Background, anchors.background},
      Placement{DecorationSlot::Character, {}},
      Placement{DecorationSlot::Foreground, foreground},
      Placement{DecorationSlot::Title, anchors.title}};
  std::stable_sort(placements.begin(), placements.end(),
                   [](const Placement &a, const Placement &b) {
                     return a.position[2] > b.position[2];
                   });
  for (const auto &[slot, position] : placements) {
    auto &part = parts_[slotIndex(slot)];
    if (!part.entry) {
      continue;
    }
    const ImVec2 anchor{origin.x + position[0] * scale,
                        origin.y + position[1] * scale};
    const auto drawFrame = [&](const ResourceId &resource, float opacity,
                               bool additive) {
      if (resource.empty() || opacity <= 0) {
        return;
      }
      auto [it, inserted] = part.textures.try_emplace(
          additive ? resource.path() + ":add" : resource.path());
      auto &texture = it->second;
      if (inserted) {
        texture = loadDecorationTexture(renderer, resource);
        if (additive && texture.valid()) {
          SDL_SetTextureBlendMode(render::sdl3::texture(texture),
                                  SDL_BLENDMODE_ADD);
        }
      }
      if (texture.valid()) {
        const auto tint =
            IM_COL32(255, 255, 255, static_cast<int>(255 * opacity));
        const auto *quad =
            part.animation ? part.animation->quad(resource) : nullptr;
        drawSprite(draw, texture, quad, anchor, scale, tint);
      }
    };
    if (part.animation) {
      const bool body = slot == DecorationSlot::Character;
      part.animation->update(seconds * (body ? characterRate : 1),
                             moving && body, edge && body);
      for (const auto &sprite : part.animation->sprites()) {
        drawFrame(*sprite.image, sprite.opacity, sprite.additive);
      }
    } else {
      drawFrame(part.entry->thumbnail, 1, false);
    }
  }
}
} // namespace dnx
