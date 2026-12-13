#include <utility>

#include <dnx/chart.h>
#include <dnx/scene_presentation.h>

namespace dnx {
SceneBackground SceneBackground::forChart(const Library &library,
                                          const SongEntry &song,
                                          const ChartMedia &media,
                                          BackgroundDisplay display) {
  SceneBackground source;
  if (display == BackgroundDisplay::Off) {
    return source;
  }
  if (!media.cover.empty()) {
    source.cover = library.resolve(song, media.cover);
  }
  if (display == BackgroundDisplay::Bga && media.bga) {
    source.bga = {library.resolveBga(song, media.bga->file), media.bga->loop};
  }
  return source;
}

bool SceneBackground::sameVisibleSource(const SceneBackground &other,
                                        bool video, bool otherVideo) const {
  return video == otherVideo &&
         (video ? bga == other.bga : cover == other.cover);
}

void ScenePresentation::captureBackground() {
  previous_ = current_;
  auto frame = video_.takeFrame();
  previousVideo_ = frame.valid();
  background_.capture(std::move(frame));
  if (previousVideo_) {
    // A retry can use the same file at a new song time. Keep the outgoing
    // frame visible but never count it as the new timeline's first frame.
    video_.freeze();
  }
}

void ScenePresentation::resetBackgroundTransition() {
  background_.resetTransition();
  previous_ = {};
  previousVideo_ = false;
  video_.clear();
  current_.bga = {};
}

bool ScenePresentation::background(Renderer &renderer,
                                   const SceneBackground &source,
                                   std::optional<double> seconds, float blend,
                                   float shade, float dt,
                                   ui::ImageCache *images) {
  if (source.cover != current_.cover) {
    Texture cover;

    if (!source.cover.empty()) {
      if (images) {
        auto loaded = images->request(source.cover.path());
        if (!loaded) {
          background_.draw(renderer.canvas(), {}, false, blend, shade / 255.f,
                           dt);
          return false;
        }
        cover = *loaded;
      } else {
        cover = renderer.device().upload(readImage(source.cover));
      }
    }

    const bool animate =
        blend >= 1 && source.bga.path.empty() && current_.bga.path.empty();
    background_.setCover(renderer.device(), std::move(cover), animate);
    current_.cover = source.cover;
  }

  if (source.bga != current_.bga) {
    video_.setSource(source.bga, &renderer.device());
    current_.bga = source.bga;
  }

  const auto &frame = video_.frame(seconds);

  if (!seconds) {
    video_.freeze();
  }

  const bool ready = !video_.awaitingFirstFrame();
  const bool sameSource =
      blend < 1 && ready &&
      current_.sameVisibleSource(previous_, frame.valid(), previousVideo_);
  background_.draw(renderer.canvas(), frame.view(), sameSource, blend,
                   shade / 255.f, dt);
  return ready;
}

void ScenePresentation::clear() {
  resetBackgroundTransition();
  background_ = {};
  current_ = {};
}
} // namespace dnx
