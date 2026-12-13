#include "dnx/scene_presentation.h"
#include "dnx/chart.h"
#include "dnx/game/presentation.h"
#include <algorithm>
#include <utility>

namespace dnx {
SceneBackground SceneBackground::forChart(const Library &library,
                                          const SongEntry &song,
                                          const ChartMedia &media,
                                          BackgroundDisplay display) {
  SceneBackground source;
  if (display == BackgroundDisplay::Off)
    return source;
  if (!media.cover.empty())
    source.cover = library.resolve(song, media.cover);
  if (display == BackgroundDisplay::Bga && media.bga)
    source.bga = {library.resolveBga(song, media.bga->file), media.bga->loop};
  return source;
}

bool SceneBackground::sameVisibleSource(const SceneBackground &other,
                                        bool video, bool otherVideo) const {
  return video == otherVideo &&
         (video ? bga == other.bga : cover == other.cover);
}

void ScenePresentation::captureBackground() {
  coverFade_.reset();
  initialized_ = false;
  previous_ = current_;
  previousBackground_ = video_.takeFrame();
  previousVideo_ = previousBackground_.valid();
  if (previousVideo_) {
    // A retry can use the same file at a new song time. Keep the outgoing
    // frame visible but never count it as the new timeline's first frame.
    video_.freeze();
  } else {
    previousBackground_ = cover_;
  }
}

void ScenePresentation::resetBackgroundTransition() {
  previousBackground_ = {};
  coverFade_.reset();
  initialized_ = false;
  previous_ = {};
  previousVideo_ = false;
  video_.clear();
  current_.bga = {};
}

void ScenePresentation::changeCover(Renderer &renderer) {
  if (!coverFade_) {
    previousBackground_ = cover_;
  } else if (!coverFade_->fade.hidden()) {
    // Only an interrupted mix needs a snapshot. Keep the shade separate
    // and bound memory independently of the number of rapid selections.
    auto &device = renderer.device();
    const auto view = renderer.viewport().bounds;
    auto mix = device.createTarget(
        {std::max(1, int(view.w)), std::max(1, int(view.h))});
    {
      render::Device::Target target(device, mix);
      renderer.canvas().clear({0, 0, 0, 1});
      game::drawBackground(renderer.canvas(),
                           {previousBackground_.view(), cover_.view(), {}},
                           coverFade_->fade.opacity(), 0);
    }
    previousBackground_ = std::move(mix);
  }
  coverFade_.emplace();
}

bool ScenePresentation::background(Renderer &renderer,
                                   const SceneBackground &source,
                                   std::optional<double> seconds, float blend,
                                   float shade, float dt) {
  const bool coverChanged = source.cover != current_.cover;
  if (coverChanged) {
    if (initialized_ && blend >= 1 && source.bga.path.empty() &&
        current_.bga.path.empty())
      changeCover(renderer);
    cover_ =
        source.cover.empty() ? Texture{} : renderer.loadImage(source.cover);
    current_.cover = source.cover;
  }
  if (source.bga != current_.bga) {
    video_.setSource(source.bga, &renderer.device());
    current_.bga = source.bga;
  }
  const auto &frame = video_.frame(seconds);
  if (!seconds)
    video_.freeze();
  const bool ready = !video_.awaitingFirstFrame();
  initialized_ = true;
  if (coverFade_) {
    // The change frame includes the previous selection's time. The next
    // delta includes decoding and uploading the new cover. Neither interval
    // represents time for which the prepared blend was on screen.
    if (coverFade_->prepared)
      coverFade_->fade.advance(true, dt, ui::Fade::selection);
    else if (!coverChanged)
      coverFade_->prepared = true;
    blend = coverFade_->fade.opacity();
    if (coverFade_->fade.visible())
      coverFade_.reset();
  } else if (blend < 1 && ready &&
             current_.sameVisibleSource(previous_, frame.valid(),
                                        previousVideo_))
    blend = 1;
  if (blend >= 1)
    previousBackground_ = {};
  game::drawBackground(
      renderer.canvas(),
      {previousBackground_.view(), cover_.view(), frame.view()}, blend,
      shade / 255.f);
  return ready;
}

void ScenePresentation::clear() {
  resetBackgroundTransition();
  cover_ = {};
  current_ = {};
}
} // namespace dnx
