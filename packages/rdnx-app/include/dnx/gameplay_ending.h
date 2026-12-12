#pragma once
#include "dnx/animation_scene.h"
#include "dnx/game/presentation.h"
#include "dnx/game/session.h"

namespace dnx {
struct Theme;
class GameplayEnding {
public:
  void load(Renderer &renderer, const Theme &theme);
  game::EndingClips clips() const {
    return {ap_.clip(), fc_.clip(), failed_.clip()};
  }
  game::EndingDurations durations() const { return clips().durations(); }

private:
  AnimationScene ap_, fc_, failed_;
};
} // namespace dnx
