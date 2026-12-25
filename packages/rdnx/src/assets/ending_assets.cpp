#include <dnx/ending_assets.h>
#include <dnx/theme.h>

namespace dnx {
void EndingAssets::load(ThemeLoader &loader) {
  const auto load = [&](const ResourceId &file) {
    auto asset = loader.loadAnimation(file);
    game::EndingClips::validate(asset.composition());
    return asset;
  };
  ap_ = loader.theme().load("animations.ending.ap", load);
  fc_ = loader.theme().load("animations.ending.fc", load);
  failed_ = loader.theme().load("animations.ending.failed", load);
}
} // namespace dnx
