#include "frame_pacer.h"

namespace dnx::render::detail {
void FramePacer::reset(FrameMode mode, std::uint64_t now) {
  mode_ = mode;
  period_ = mode == FrameMode::Fps60    ? 1000000000ull / 60
            : mode == FrameMode::Fps120 ? 1000000000ull / 120
                                        : 0;
  sampleStart_ = now;
  deadline_ = period_ ? now + period_ : 0;
  frames_ = 0;
  fps_ = 0;
}

void FramePacer::finish(std::uint64_t now) {
  if (period_ != 0) {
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
} // namespace dnx::render::detail
