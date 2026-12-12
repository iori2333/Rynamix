#pragma once

#include "dnx/animation.h"
#include "dnx/render.h"
#include <memory>

namespace dnx {
struct AnimationAssets;
// One layered clip. Related clips can share textures and vertex buffers.
class AnimationScene {
public:
  struct Cache {
    std::map<ResourceId, std::shared_ptr<std::vector<Point>>> buffers;
  };
  static AnimationScene read(const AnimationAssets &assets, Cache &cache);
  const AnimationClip &clip() const { return timeline_; }
  void draw(Renderer &renderer, double elapsed);

private:
  struct Mesh {
    std::size_t offset, frames;
    std::vector<Point> uv;
    std::vector<int> indices;
  };
  struct Layer {
    std::shared_ptr<const Texture> texture;
    std::string geometry;
    int order = 0;
    Point size{}, pivot{.5f, .5f};
    SDL_FColor color{1, 1, 1, 1};
    SDL_BlendMode blend = SDL_BLENDMODE_BLEND;
    AnimationTrack x, y, scaleX, scaleY, rotation, opacity;
  };
  AnimationClip timeline_;
  std::vector<Layer> layers_;
  std::map<std::string, Mesh> meshes_;
  std::shared_ptr<const std::vector<Point>> vertices_;
  std::vector<Point> scratch_;
};
} // namespace dnx
