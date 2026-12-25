#pragma once

#include <map>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include <dnx/render.h>
#include <dnx/render/composition.h>
#include <dnx/resources.h>

namespace dnx {
struct AnimationAssets;

// One unified animation composition. Related clips can share textures and
// vertex buffers through Cache.
class AnimationAsset {
public:
  struct Cache {
    std::map<ResourceId, std::shared_ptr<std::vector<render::Point>>> buffers;
  };

  static AnimationAsset read(const AnimationAssets &assets, Cache &cache,
                             std::span<const std::string_view> variants = {});
  static AnimationAsset read(const AnimationAssets &assets,
                             std::span<const std::string_view> variants = {});

  const render::AnimationComposition &composition() const {
    return composition_;
  }
  render::AnimationComposition &composition() { return composition_; }
  render::AnimationComposition take() { return std::move(composition_); }

private:
  std::vector<std::shared_ptr<const Texture>> textures_;
  std::shared_ptr<const std::vector<render::Point>> vertices_;
  render::AnimationComposition composition_;
};
} // namespace dnx
