#pragma once
#include "dnx/render.h"

namespace dnx {
class ScenePresentation {
public:
  void background(Renderer &renderer, const std::filesystem::path &cover,
                  float shade);
  void beginForeground(Renderer &renderer);
  void composeForeground(Renderer &renderer, float opacity);
  void clear();

private:
  Texture cover_, foreground_;
  std::filesystem::path coverPath_;
};
} // namespace dnx
