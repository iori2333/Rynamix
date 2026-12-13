#include "dnx/ending_assets.h"
#include "dnx/theme.h"

namespace dnx {
void EndingAssets::load(Renderer &r, const Theme &theme) {
  AnimationScene::Cache cache;
  AnimationLoader loader(r);
  const auto load = [&](const ResourceId &file) {
    auto scene = AnimationScene::read(loader.load(file), cache);
    game::EndingClips::validate(scene.clip());
    return scene;
  };
  ap_ = theme.load("animations.ending.ap", load);
  fc_ = theme.load("animations.ending.fc", load);
  failed_ = theme.load("animations.ending.failed", load);
}
} // namespace dnx
