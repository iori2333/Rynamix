#pragma once

#include "dnx/game/layered_clip.h"
#include "dnx/render.h"
#include <memory>

namespace dnx {
struct AnimationAssets;
// One layered clip. Related clips can share textures and vertex buffers.
class AnimationScene {
public:
  struct Cache {
    std::map<ResourceId, std::shared_ptr<std::vector<render::Point>>> buffers;
  };
  static AnimationScene read(const AnimationAssets &assets, Cache &cache);
  const game::LayeredClip &clip() const { return clip_; }

private:
  std::vector<std::shared_ptr<const Texture>> textures_;
  std::shared_ptr<const std::vector<render::Point>> vertices_;
  game::LayeredClip clip_;
};
} // namespace dnx
