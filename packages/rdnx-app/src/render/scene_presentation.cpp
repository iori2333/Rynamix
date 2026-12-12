#include "dnx/scene_presentation.h"
#include "dnx/game/background.h"
#include <utility>

namespace dnx {
void ScenePresentation::captureBackground() {
  previousBackground_ = video_.takeFrame();
  if (!previousBackground_.valid()) {
    previousBackground_ = std::move(cover_);
    coverPath_.clear();
  }
  video_.setSource({});
}

void ScenePresentation::resetBackgroundTransition() {
  previousBackground_ = {};
  video_.setSource({});
}

bool ScenePresentation::background(Renderer &renderer, const ResourceId &cover,
                                   const ResourceId &bga,
                                   std::optional<double> seconds, float blend,
                                   float shade) {
  if (cover != coverPath_) {
    cover_ = cover.empty() ? Texture{} : renderer.loadImage(cover);
    coverPath_ = cover;
  }
  video_.setSource(bga, renderer.handle());
  const auto &frame = video_.frame(renderer, seconds);
  if (!seconds) {
    video_.freeze();
  }
  const auto &target = frame.valid() ? frame : cover_;
  if (blend >= 1) {
    previousBackground_ = {};
  }
  game::drawBackground(renderer.canvas(), previousBackground_.view(),
                       target.valid() ? 1 : 1 - blend);
  game::drawBackground(renderer.canvas(), target.view(), blend);
  renderer.fillRect(0, 0, canvas::width, canvas::height,
                    {0, 0, 0, static_cast<Uint8>(shade)});
  return !video_.awaitingFirstFrame();
}

void ScenePresentation::beginForeground(Renderer &r) {
  const auto size = r.device().outputSize();
  if (!foreground_.valid() || size.width != foreground_.w ||
      size.height != foreground_.h)
    foreground_ = r.device().createTarget(size);
  target_.emplace(r.device(), foreground_);
  r.canvas().clear({0, 0, 0, 0});
}
void ScenePresentation::composeForeground(Renderer &r, float opacity) {
  target_.reset();
  r.device().composite(foreground_.view(), opacity);
}
void ScenePresentation::clear() {
  target_.reset();
  previousBackground_ = {};
  foreground_ = {};
  cover_ = {};
  coverPath_.clear();
  video_.clear();
}
} // namespace dnx
