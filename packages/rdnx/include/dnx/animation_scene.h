#pragma once

#include <map>
#include <memory>

#include <dnx/render.h>
#include <dnx/render/layered_clip.h>
#include <dnx/resources.h>

namespace dnx {
struct AnimationAssets;

// One layered clip. Related clips can share textures and vertex buffers.
class AnimationScene {
public:
  struct Cache {
    std::map<ResourceId, std::shared_ptr<std::vector<render::Point>>> buffers;
  };

  static AnimationScene read(const AnimationAssets &assets, Cache &cache);
  const render::LayeredClip &clip() const { return clip_; }

private:
  std::vector<std::shared_ptr<const Texture>> textures_;
  std::shared_ptr<const std::vector<render::Point>> vertices_;
  render::LayeredClip clip_;
};
} // namespace dnx
