#include "dnx/frame_pacer.h"
#include <stdexcept>

namespace dnx {
void FramePacer::setMode(SDL_Renderer *renderer, FrameMode mode) {
  if (!SDL_SetRenderVSync(renderer, mode == FrameMode::VSync ? 1 : 0)) {
    throw std::runtime_error(SDL_GetError());
  }
  mode_ = mode;
  period_ = mode == FrameMode::Fps60    ? 1000000000ull / 60
            : mode == FrameMode::Fps120 ? 1000000000ull / 120
                                        : 0;
  sampleStart_ = SDL_GetTicksNS();
  deadline_ = sampleStart_ + period_;
  frames_ = 0;
  fps_ = 0;
}
void FramePacer::finishFrame() {
  auto now = SDL_GetTicksNS();
  if (period_ != 0) {
    if (now < deadline_) {
      SDL_DelayPrecise(deadline_ - now);
    }
    now = SDL_GetTicksNS();
    deadline_ += period_;
    if (deadline_ <= now) {
      deadline_ = now + period_;
    }
  }
  ++frames_;
  const auto elapsed = now - sampleStart_;
  if (elapsed >= 500000000ull) {
    fps_ = static_cast<double>(frames_) * 1000000000.0 / elapsed;
    frames_ = 0;
    sampleStart_ = now;
  }
}
} // namespace dnx
