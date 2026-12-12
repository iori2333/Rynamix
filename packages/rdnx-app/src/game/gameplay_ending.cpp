#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_theme.h"
#include <stdexcept>

namespace dnx {
void GameplayEnding::load(Renderer &r, const GameplayTheme &theme) {
  AnimationScene::Cache cache;
  AnimationLoader loader(r);
  const auto load = [&](const ResourceId &file) {
    auto scene = AnimationScene::read(loader.load(file), cache);
    if (scene.clip().timeline.loops() || scene.clip().timeline.duration() > 15)
      throw std::invalid_argument("invalid ending duration");
    return scene;
  };
  ap_ = theme.load("animations.ending.ap", load);
  fc_ = theme.load("animations.ending.fc", load);
  failed_ = theme.load("animations.ending.failed", load);
}

void GameplayEnding::draw(Renderer &r, const game::EndingState &ending) {
  renderer_.draw(r.canvas(), clips(), ending);
}
} // namespace dnx
