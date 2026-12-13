#pragma once

#include "dnx/decoration_animation.h"
#include "dnx/render.h"
#include "dnx/ui/fade.h"

namespace dnx {
Texture loadDecorationTexture(Renderer &renderer, const ResourceId &image);

class DecorationView {
public:
  void select(const DecorationCatalog &catalog,
              const DecorationSelection &selection, float seconds);
  bool empty() const;
  void clear() {
    parts_ = {};
    switches_ = {};
  }
  void draw(Renderer &renderer, render::Point origin, float scale,
            double seconds, float characterRate, bool moving, bool edge,
            float opacity);

private:
  struct Part {
    const DecorationEntry *entry = nullptr;
    std::unique_ptr<DecorationAnimation> animation;
    std::unordered_map<std::string, Texture> textures;
  };
  std::array<Part, decorationSlots.size()> parts_;
  std::array<ui::ContentSwitch<const DecorationEntry *>, decorationSlots.size()>
      switches_;
};
} // namespace dnx
