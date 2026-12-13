#include "dnx/decoration_view.h"
#include "dnx/print.h"
#include "dnx/render/sdl3.h"
#include <algorithm>

namespace dnx {
namespace {
std::array<render::Vertex, 4> vertices(const Texture &texture,
                                       const DecorationQuad *quad,
                                       render::Point anchor, float scale,
                                       float opacity) {
  const DecorationQuad centered{
      -texture.w / 2.f, -texture.h / 2.f, float(texture.w), 0, 0,
      float(texture.h)};
  const auto [x, y, ux, uy, vx, vy] = quad ? *quad : centered;
  auto vertex = [&](float u, float v) {
    const float px = anchor.x + (x + ux * u + vx * v) * scale;
    const float py = anchor.y + (y + uy * u + vy * v) * scale;
    return render::Vertex{{px, py}, {1, 1, 1, opacity}, {u, v}};
  };
  return {vertex(0, 0), vertex(1, 0), vertex(1, 1), vertex(0, 1)};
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
                            const DecorationSelection &selection,
                            float seconds) {
  for (const auto slot : decorationSlots) {
    const auto index = slotIndex(slot);
    const auto *entry = switches_[index].update(
        selectedDecoration(catalog[index], selection.paths[index]), seconds);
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

template <class Paint>
void DecorationView::drawParts(Renderer &renderer, render::Point origin,
                               float scale, double seconds, float characterRate,
                               bool moving, bool edge, Paint paint) {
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
    const render::Point anchor{origin.x + position[0] * scale,
                               origin.y + position[1] * scale};
    const auto drawFrame = [&](const ResourceId &resource, float opacity,
                               bool additive) {
      opacity *= switches_[slotIndex(slot)].opacity();
      if (resource.empty() || opacity <= 0) {
        return;
      }
      auto [it, inserted] = part.textures.try_emplace(
          additive ? resource.path() + ":add" : resource.path());
      auto &texture = it->second;
      if (inserted) {
        texture = loadDecorationTexture(renderer, resource);
      }
      if (texture.valid()) {
        const auto *quad =
            part.animation ? part.animation->quad(resource) : nullptr;
        paint(texture, vertices(texture, quad, anchor, scale, opacity),
              additive);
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

void DecorationView::draw(Renderer &renderer, render::Point origin, float scale,
                          double seconds, float characterRate, bool moving,
                          bool edge, float opacity) {
  drawParts(renderer, origin, scale, seconds, characterRate, moving, edge,
            [&](const Texture &texture, auto quad, bool additive) {
              for (auto &vertex : quad)
                vertex.color.a *= opacity;
              const auto blend =
                  additive ? render::BlendMode::Add : render::BlendMode::Alpha;
              renderer.canvas().quad(texture.view(), quad, blend);
            });
}

// Decoration catalog adapter, removed when the catalog migrates.
void DecorationView::draw(ImDrawList &draw, Renderer &renderer, ImVec2 origin,
                          float scale, double seconds, float characterRate,
                          bool moving, bool edge) {
  drawParts(
      renderer, {origin.x, origin.y}, scale, seconds, characterRate, moving,
      edge, [&](const Texture &texture, const auto &quad, bool additive) {
        auto *native = render::sdl3::texture(texture);
        if (additive)
          SDL_SetTextureBlendMode(native, SDL_BLENDMODE_ADD);
        auto point = [&](int i) {
          return ImVec2{quad[i].position.x, quad[i].position.y};
        };
        const auto tint =
            IM_COL32(255, 255, 255, int(255 * quad.front().color.a));
        draw.AddImageQuad(ImTextureRef{reinterpret_cast<ImTextureID>(native)},
                          point(0), point(1), point(2), point(3), {0, 0},
                          {1, 0}, {1, 1}, {0, 1}, tint);
      });
}
} // namespace dnx
