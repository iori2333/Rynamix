#pragma once

#include <dnx/render/composition.h>

namespace dnx::game {
struct EndingState;
struct EndingDurations;

struct EndingClips {
  const render::AnimationComposition &allPerfect;
  const render::AnimationComposition &fullCombo;
  const render::AnimationComposition &failed;
  static void validate(const render::AnimationComposition &clip);
  EndingDurations durations() const;
};

class EndingRenderer {
public:
  void draw(render::Canvas &renderer, EndingClips clips,
            const EndingState &state);

private:
  render::CompositionRenderer renderer_;
};
} // namespace dnx::game
