#pragma once
#include "dnx/bga.h"
#include "dnx/render.h"
#include "dnx/resources.h"

namespace dnx {
class ScenePresentation {
public:
  void prepareBga(Renderer &renderer, const ResourceId &bga);
  void background(Renderer &renderer, const ResourceId &cover, float shade,
                  const ResourceId &bga = {}, double bars = 0,
                  double seconds = 0, float bgaOpacity = 1,
                  double audioBars = 0,
                  std::span<const JudgmentEvent> events = {},
                  float coverOpacity = 1);
  void beginForeground(Renderer &renderer);
  void composeForeground(Renderer &renderer, float opacity);
  void clear();

private:
  Texture cover_, foreground_;
  ResourceId coverPath_;
  Bga bga_;
  ResourceId bgaPath_;
};
} // namespace dnx
