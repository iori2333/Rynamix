#pragma once
#include "dnx/render/layered_clip.h"

namespace dnx::game {
struct EndingState;
struct EndingDurations;

struct BackgroundFrame {
  render::TextureView previous, cover, video;
};
void drawBackground(render::Canvas &canvas, const BackgroundFrame &frame,
                    float blend, float shade);

struct EndingClips {
  const render::LayeredClip &allPerfect;
  const render::LayeredClip &fullCombo;
  const render::LayeredClip &failed;
  EndingDurations durations() const;
};

class EndingRenderer {
public:
  void draw(render::Canvas &renderer, EndingClips clips,
            const EndingState &state);

private:
  render::LayeredRenderer layers_;
};
} // namespace dnx::game
