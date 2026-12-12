#pragma once
#include "dnx/game/input.h"
#include "dnx/game/judgment.h"

namespace dnx::game {
struct MixerState {
  std::array<float, 2> positions{canvas::centerY, canvas::centerY};
  std::array<std::optional<PointerFrame::Id>, 2> captured;
  void advance(const Chart &chart, double bars, double dt, AutoMode mode);
  void seek(const Chart &chart, double bars, AutoMode mode);
};

} // namespace dnx::game
