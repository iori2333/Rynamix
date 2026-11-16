#pragma once
#include "dnx/render.h"
#include "dnx/resources.h"

namespace dnx {
class ScenePresentation {
public:
  void background(Renderer &renderer, const ResourceId &cover, float shade);
  void beginForeground(Renderer &renderer);
  void composeForeground(Renderer &renderer, float opacity);
  void clear();

private:
  Texture cover_, foreground_;
  ResourceId coverPath_;
};
} // namespace dnx
