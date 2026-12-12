#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_theme.h"
#include <stdexcept>

namespace dnx {
void GameplayEnding::load(Renderer &r, const GameplayTheme &theme) {
  AnimationScene::Cache cache;
  AnimationLoader loader(r);
  const auto load = [&](const ResourceId &file) {
    auto scene = AnimationScene::read(loader.load(file), cache);
    if (scene.clip().loops() || scene.clip().duration() > 15)
      throw std::invalid_argument("invalid ending duration");
    return scene;
  };
  ap_ = theme.load("animations.ending.ap", load);
  fc_ = theme.load("animations.ending.fc", load);
  failed_ = theme.load("animations.ending.failed", load);
  reset();
}

AnimationScene *GameplayEnding::current() {
  switch (kind_) {
  case EndingKind::AllPerfect:
    return &ap_;
  case EndingKind::FullCombo:
    return &fc_;
  case EndingKind::Failed:
    return &failed_;
  default:
    return nullptr;
  }
}

void GameplayEnding::reset() { begin(EndingKind::None); }
void GameplayEnding::begin(EndingKind kind) {
  kind_ = kind;
  player_.seek();
}
bool GameplayEnding::update(double dt, bool musicFinished) {
  player_.advance(dt);
  const auto *scene = current();
  const bool done = !scene || player_.reached(scene->clip().duration());
  return done && (failed() || musicFinished);
}
void GameplayEnding::draw(Renderer &r) {
  if (auto *scene = current();
      scene && !player_.reached(scene->clip().duration()))
    scene->draw(r, player_.elapsed());
}
} // namespace dnx
