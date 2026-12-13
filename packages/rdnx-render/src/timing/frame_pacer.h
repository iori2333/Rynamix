#pragma once

#include <cstdint>

#include <dnx/render/frame_mode.h>

namespace dnx::render::detail {
class FramePacer {
public:
  void reset(FrameMode mode, std::uint64_t now);

  std::uint64_t delay(std::uint64_t now) const {
    return now < deadline_ ? deadline_ - now : 0;
  }

  void finish(std::uint64_t now);
  FrameMode mode() const { return mode_; }
  double fps() const { return fps_; }

private:
  FrameMode mode_ = FrameMode::Unlimited;
  std::uint64_t period_ = 0, deadline_ = 0, sampleStart_ = 0, frames_ = 0;
  double fps_ = 0;
};
} // namespace dnx::render::detail
