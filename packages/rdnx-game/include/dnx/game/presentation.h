#pragma once

#include <dnx/render/layered_clip.h>

namespace dnx::game {
struct EndingState;
struct EndingDurations;

struct EndingClips {
  const render::LayeredClip &allPerfect;
  const render::LayeredClip &fullCombo;
  const render::LayeredClip &failed;
  static void validate(const render::LayeredClip &clip);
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
