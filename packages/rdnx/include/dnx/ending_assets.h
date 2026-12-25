#pragma once

#include <dnx/animation_asset.h>
#include <dnx/game/presentation.h>
#include <dnx/game/session.h>

namespace dnx {
class ThemeLoader;

class EndingAssets {
public:
  void load(ThemeLoader &loader);

  game::EndingClips clips() const {
    return {ap_.composition(), fc_.composition(), failed_.composition()};
  }

  game::EndingDurations durations() const { return clips().durations(); }

private:
  AnimationAsset ap_, fc_, failed_;
};
} // namespace dnx
