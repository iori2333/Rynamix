#pragma once
#include "dnx/game/note_geometry.h"
#include "dnx/render/animation.h"
#include <optional>
#include <vector>

namespace dnx::game {
struct SideCueFrame {
  float line = 1;
  bool black = false;
};
class SideCue {
public:
  void reset(std::span<const Note> notes, double now, double lead);
  void update(std::span<const Note> notes, double now, double dt, double lead);
  SideCueFrame frame(const render::AnimationClip &animation) const;

private:
  std::size_t cursor_ = 0;
  double lastSpawn_ = -10;
  std::optional<render::AnimationPlayer> player_;
};
} // namespace dnx::game
