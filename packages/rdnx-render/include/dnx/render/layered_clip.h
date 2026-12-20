#pragma once

#include <optional>

#include <dnx/render/animation.h>
#include <dnx/render/canvas.h>

namespace dnx::render {
// Texture handles and mesh samples belong to the provider of the clip.
struct LayeredClip {
  struct Mesh {
    std::span<const Point> vertices;
    std::size_t frames = 0;
    std::vector<Point> uv;
    std::vector<int> indices;
  };

  struct Layer {
    TextureView texture;
    std::optional<std::size_t> geometry;
    int order = 0;
    Point size{}, pivot{.5f, .5f};
    Color color{};
    BlendMode blend = BlendMode::Alpha;
    AnimationTrack x, y, scaleX, scaleY, rotation, opacity;
  };

  AnimationClip timeline;
  std::vector<Layer> layers;
  std::vector<Mesh> meshes;
};

class LayeredRenderer {
public:
  void draw(Canvas &canvas, const LayeredClip &clip, double elapsed,
            float fade = 1.f);

private:
  std::vector<Vertex> scratch_;
};
} // namespace dnx::render
