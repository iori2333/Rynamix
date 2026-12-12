#pragma once
#include "dnx/game/ending.h"
#include "dnx/render/layered_clip.h"

namespace dnx::game {
struct EndingClips {
  const render::LayeredClip &allPerfect;
  const render::LayeredClip &fullCombo;
  const render::LayeredClip &failed;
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
  render::LayeredRenderer layers_;
};
} // namespace dnx::game
