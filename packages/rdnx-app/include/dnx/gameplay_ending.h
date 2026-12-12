#pragma once
#include "dnx/animation_scene.h"
#include "dnx/game/ending_renderer.h"

namespace dnx {
struct GameplayTheme;
class GameplayEnding {
public:
  void load(Renderer &renderer, const GameplayTheme &theme);
  game::EndingClips clips() const {
    return {ap_.clip(), fc_.clip(), failed_.clip()};
  }
  game::EndingDurations durations() const { return clips().durations(); }
  void draw(Renderer &renderer, const game::EndingState &ending);

private:
  game::EndingRenderer renderer_;
  AnimationScene ap_, fc_, failed_;
};
} // namespace dnx
