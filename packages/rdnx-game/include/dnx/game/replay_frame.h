#pragma once
#include "dnx/game/input.h"

namespace dnx {
inline constexpr std::size_t maxReplayFrames = 1'000'000;

struct ReplayFrame {
  double bars = 0;
  double dt = 0;
  bool interactive = false;
  bool playing = true;
  // Event timestamps are stored as nanoseconds before this frame.
  std::vector<PointerFrame::Event> events;
  std::vector<PointerFrame::Pointer> active;
};

} // namespace dnx
