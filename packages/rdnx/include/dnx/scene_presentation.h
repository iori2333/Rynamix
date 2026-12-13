#pragma once

#include <dnx/bga_video.h>
#include <dnx/game_options.h>
#include <dnx/image_assets.h>
#include <dnx/render.h>
#include <dnx/resources.h>
#include <dnx/ui/background.h>
#include <dnx/ui/image_cache.h>

namespace dnx {
struct Library;
struct SongEntry;
struct ChartMedia;

struct SceneBackground {
  ResourceId cover;
  BgaSource bga;
  static SceneBackground forChart(const Library &, const SongEntry &,
                                  const ChartMedia &, BackgroundDisplay);
  // A requested video may still be loading or may have fallen back to its
  // cover.
  bool sameVisibleSource(const SceneBackground &other, bool video,
                         bool otherVideo) const;
};

class ScenePresentation {
public:
  void captureBackground();
  void resetBackgroundTransition();
  bool background(Renderer &renderer, const SceneBackground &source,
                  std::optional<double> seconds, float blend, float shade,
                  float dt, ui::ImageCache *images = nullptr);
  void clear();

private:
  SceneBackground current_, previous_;
  ui::Background background_;
  bool previousVideo_ = false;
  BgaVideo video_;
};
} // namespace dnx
