#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include <dnx/render/frame_mode.h>

namespace dnx::render::detail {
class FramePacer {
public:
  void reset(FrameMode mode, std::uint64_t now);
  void setTrackP99(bool enabled);

  std::uint64_t delay(std::uint64_t now) const {
    return now < deadline_ ? deadline_ - now : 0;
  }

  void finish(std::uint64_t now);
  FrameMode mode() const { return mode_; }
  double fps() const { return fps_; }
  double p99Fps() const { return p99Fps_; }

private:
  static constexpr std::size_t sampleCapacity = 240;
  FrameMode mode_ = FrameMode::Unlimited;
  bool trackP99_ = false;
  std::uint64_t period_ = 0, deadline_ = 0, sampleStart_ = 0, lastFrame_ = 0,
                frames_ = 0;
  std::array<std::uint64_t, sampleCapacity> frameTimes_{};
  std::size_t sampleIndex_ = 0, sampleCount_ = 0;
  double fps_ = 0, p99Fps_ = 0;
};
} // namespace dnx::render::detail
