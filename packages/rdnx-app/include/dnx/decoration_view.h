#pragma once

#include "dnx/decoration_animation.h"
#include "dnx/render.h"
#include <imgui.h>

namespace dnx {
Texture loadDecorationTexture(Renderer &renderer, const ResourceId &image);

class DecorationView {
public:
  void select(const DecorationCatalog &catalog,
              const DecorationSelection &selection);
  bool empty() const;
  void clear() { parts_ = {}; }
  void draw(ImDrawList &draw, Renderer &renderer, ImVec2 origin, float scale,
            double seconds, float characterRate, bool moving, bool edge);

private:
  struct Part {
    const DecorationEntry *entry = nullptr;
    std::unique_ptr<DecorationAnimation> animation;
    std::unordered_map<std::string, Texture> textures;
  };
  std::array<Part, decorationSlots.size()> parts_;
};
} // namespace dnx
