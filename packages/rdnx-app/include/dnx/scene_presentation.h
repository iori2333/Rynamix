#pragma once
#include "dnx/bga_video.h"
#include "dnx/render.h"
#include "dnx/resources.h"

namespace dnx {
class ScenePresentation {
public:
  void captureBackground();
  void resetBackgroundTransition();
  bool background(Renderer &renderer, const ResourceId &cover,
                  const BgaSource &bga, std::optional<double> seconds,
                  float blend, float shade);
  // A clean retained page may reuse the last layer at the same output size.
  bool beginForeground(Renderer &renderer, bool redraw);
  void invalidateForeground() { foreground_ = {}; }
  void composeForeground(Renderer &renderer, float opacity);
  void clear();

private:
  Texture cover_, foreground_, previousBackground_;
  ResourceId coverPath_;
  BgaVideo video_;
  std::optional<render::Device::Target> target_;
};
} // namespace dnx
