#include "dnx/game/ending_renderer.h"

namespace dnx::game {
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
