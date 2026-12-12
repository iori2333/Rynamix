#pragma once
#include "dnx/game/animation.h"
#include "dnx/game/note_geometry.h"
#include <optional>
#include <vector>

namespace dnx {
struct SideCueFrame {
  float line = 1;
  bool black = false;
};
class SideCue {
public:
  void reset(std::span<const Note> notes, double now, double lead);
  void update(std::span<const Note> notes, double now, double dt, double lead);
  SideCueFrame frame(const AnimationClip &animation) const;

private:
  std::size_t cursor_ = 0;
  double lastSpawn_ = -10;
  std::optional<AnimationPlayer> player_;
};
} // namespace dnx
