#pragma once
#include "dnx/game/animation.h"
#include "dnx/game/ending.h"
#include "dnx/render/canvas.h"
#include <optional>
#include <span>

namespace dnx::game {
// Texture handles and mesh samples belong to the provider of the clip.
struct LayeredClip {
  struct Mesh {
    std::span<const render::Point> vertices;
    std::size_t frames = 0;
    std::vector<render::Point> uv;
    std::vector<int> indices;
  };
  struct Layer {
    render::TextureView texture;
    std::optional<std::size_t> geometry;
    int order = 0;
    render::Point size{}, pivot{.5f, .5f};
    render::Color color{};
    render::BlendMode blend = render::BlendMode::Alpha;
    AnimationTrack x, y, scaleX, scaleY, rotation, opacity;
  };
  AnimationClip timeline;
  std::vector<Layer> layers;
  std::vector<Mesh> meshes;
};

struct EndingClips {
  const LayeredClip &allPerfect;
  const LayeredClip &fullCombo;
  const LayeredClip &failed;
  EndingDurations durations() const {
    return {allPerfect.timeline.duration(), fullCombo.timeline.duration(),
            failed.timeline.duration()};
  }
};

class EndingRenderer {
public:
  void draw(render::Canvas &renderer, EndingClips clips,
            const EndingState &state);

private:
  void drawClip(render::Canvas &renderer, const LayeredClip &clip,
                double elapsed);
  std::vector<render::Vertex> scratch_;
};
} // namespace dnx::game
