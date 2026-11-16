#pragma once
#include "dnx/frame_mode.h"
#include <SDL3/SDL.h>

namespace dnx {
class FramePacer {
public:
  void setMode(SDL_Renderer *renderer, FrameMode mode);
  void finishFrame();
  FrameMode mode() const { return mode_; }
  double fps() const { return fps_; }

private:
  FrameMode mode_ = FrameMode::VSync;
  Uint64 period_ = 0, deadline_ = 0, sampleStart_ = 0, frames_ = 0;
  double fps_ = 0;
};
} // namespace dnx
