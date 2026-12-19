#include <algorithm>

#include "frame_pacer.h"

namespace dnx::render::detail {
void FramePacer::reset(FrameMode mode, std::uint64_t now) {
  mode_ = mode;
  period_ = mode == FrameMode::Fps60    ? 1000000000ull / 60
            : mode == FrameMode::Fps120 ? 1000000000ull / 120
                                        : 0;
  sampleStart_ = now;
  lastFrame_ = now;
  deadline_ = period_ ? now + period_ : 0;
  frames_ = 0;
  sampleIndex_ = 0;
  sampleCount_ = 0;
  fps_ = 0;
  p99Fps_ = 0;
}

void FramePacer::setTrackP99(bool enabled) {
  if (trackP99_ == enabled) {
    return;
  }
  trackP99_ = enabled;
  lastFrame_ = 0;
  sampleIndex_ = 0;
  sampleCount_ = 0;
  p99Fps_ = 0;
}

void FramePacer::finish(std::uint64_t now) {
  if (period_ != 0) {
    deadline_ += period_;
    if (deadline_ <= now) {
      deadline_ = now + period_;
    }
  }
  if (trackP99_) {
    if (lastFrame_ != 0 && now > lastFrame_) {
      frameTimes_[sampleIndex_] = now - lastFrame_;
      sampleIndex_ = (sampleIndex_ + 1) % sampleCapacity;
      if (sampleCount_ < sampleCapacity) {
        ++sampleCount_;
      }
    }
    lastFrame_ = now;
  }
  ++frames_;
  const auto elapsed = now - sampleStart_;
  if (elapsed >= 500000000ull) {
    fps_ = static_cast<double>(frames_) * 1000000000.0 / elapsed;
    if (trackP99_ && sampleCount_ > 0) {
      std::array<std::uint64_t, sampleCapacity> sorted{};
      std::copy_n(frameTimes_.begin(), sampleCount_, sorted.begin());
      const std::size_t p99Index =
          std::min(sampleCount_ - 1, (sampleCount_ * 99) / 100);
      std::nth_element(sorted.begin(), sorted.begin() + p99Index,
                       sorted.begin() + sampleCount_);
      p99Fps_ = sorted[p99Index] > 0
                    ? 1000000000.0 / static_cast<double>(sorted[p99Index])
                    : 0.0;
    }
    frames_ = 0;
    sampleStart_ = now;
  }
}
} // namespace dnx::render::detail
