#pragma once

#include "dnx/game/note_geometry.h"
#include "dnx/input.h"
#include <array>
#include <optional>

namespace dnx {
class DecorationMotion {
public:
  static constexpr float displayScale = .8f;
  explicit DecorationMotion(Point origin, Point topLeft = {},
                            Point bottomRight = {canvas::width,
                                                 canvas::height});
  bool process(const PointerInput::Event &event, bool canGrab);
  void update(double seconds);
  void stop();
  Point origin() const { return origin_; }
  bool moving() const { return moving_; }
  bool takeCollision();

private:
  struct Sample {
    Point velocity{};
    Uint64 time = 0;
  };
  void drag(const PointerInput::Event &event);

  Point origin_;
  Point minimum_;
  Point maximum_;
  Point velocity_{};
  Point pointer_{};
  std::optional<PointerInput::Id> grabbed_;
  std::array<Sample, 3> samples_{};
  std::size_t nextSample_ = 0;
  Uint64 sampleTime_ = 0;
  bool moving_ = false;
  bool collision_ = false;
};
} // namespace dnx
