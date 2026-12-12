#include "dnx/scene_presentation.h"
#include "dnx/chart.h"
#include "dnx/game/presentation.h"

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
  previous_ = {};
  previousVideo_ = false;
  video_.clear();
  current_.bga = {};
}

bool ScenePresentation::background(Renderer &renderer,
                                   const SceneBackground &source,
                                   std::optional<double> seconds, float blend,
                                   float shade) {
  if (source.cover != current_.cover) {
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
  if (blend < 1 && ready &&
      current_.sameVisibleSource(previous_, frame.valid(), previousVideo_))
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
