#include <stdexcept>

#include <dnx/game/presentation.h>
#include <dnx/game/session.h>

namespace dnx::game {
void EndingClips::validate(const render::LayeredClip &clip) {
  if (clip.timeline.loops() || clip.timeline.duration() > 15) {
    throw std::invalid_argument("invalid ending duration");
  }
}

EndingDurations EndingClips::durations() const {
  return {allPerfect.timeline.duration(), fullCombo.timeline.duration(),
          failed.timeline.duration()};
}

void EndingRenderer::draw(render::Canvas &renderer, EndingClips clips,
                          const EndingState &state) {
  switch (state.kind) {
  case EndingKind::AllPerfect:
    layers_.draw(renderer, clips.allPerfect, state.elapsed);
    break;
  case EndingKind::FullCombo:
    layers_.draw(renderer, clips.fullCombo, state.elapsed);
    break;
  case EndingKind::Failed:
    layers_.draw(renderer, clips.failed, state.elapsed);
    break;
  case EndingKind::None:
  case EndingKind::Cleared:
    break;
  }
}
} // namespace dnx::game
