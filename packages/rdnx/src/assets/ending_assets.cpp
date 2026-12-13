#include "dnx/ending_assets.h"
#include "dnx/theme.h"

namespace dnx {
void EndingAssets::load(ThemeLoader &loader) {
  AnimationScene::Cache cache;
  const auto load = [&](const ResourceId &file) {
    auto scene = AnimationScene::read(loader.animation(file), cache);
    game::EndingClips::validate(scene.clip());
    return scene;
  };
  ap_ = loader.theme().load("animations.ending.ap", load);
  fc_ = loader.theme().load("animations.ending.fc", load);
  failed_ = loader.theme().load("animations.ending.failed", load);
}
} // namespace dnx
