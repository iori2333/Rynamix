#include <stdexcept>

#include <dnx/game/presentation.h>
#include <dnx/game/session.h>

namespace dnx::game {
void EndingClips::validate(const render::AnimationComposition &clip) {
  if (clip.loop || !(clip.duration > 0 && clip.duration <= 15)) {
    throw std::invalid_argument("invalid ending duration");
  }
}

EndingDurations EndingClips::durations() const {
  return {allPerfect.duration, fullCombo.duration, failed.duration};
}

void EndingRenderer::draw(render::Canvas &renderer, EndingClips clips,
                          const EndingState &state) {
  const render::AnimationComposition *clip = nullptr;
  switch (state.kind) {
  case EndingKind::AllPerfect:
    clip = &clips.allPerfect;
    break;
  case EndingKind::FullCombo:
    clip = &clips.fullCombo;
    break;
  case EndingKind::Failed:
    clip = &clips.failed;
    break;
  case EndingKind::None:
  case EndingKind::Cleared:
    return;
  }
  renderer_.draw(renderer, *clip, state.elapsed);
}
} // namespace dnx::game
