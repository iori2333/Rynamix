#pragma once

#include "dnx/game/input.h"
#include "dnx/game/note_geometry.h"
#include <array>
#include <cstdint>
#include <optional>

namespace dnx {
class DecorationMotion {
public:
  static constexpr float displayScale = .8f;
  explicit DecorationMotion(Point origin, Point topLeft = {},
                            Point bottomRight = {canvas::width,
                                                 canvas::height});
  bool process(const PointerFrame::Event &event, bool canGrab);
  void update(double seconds);
  void stop();
  Point origin() const { return origin_; }
  bool moving() const { return moving_; }
  bool takeCollision();

private:
  struct Sample {
    Point velocity{};
    std::uint64_t time = 0;
  };
  void drag(const PointerFrame::Event &event);

  Point origin_;
  Point minimum_;
  Point maximum_;
  Point velocity_{};
  Point pointer_{};
  std::optional<PointerFrame::Id> grabbed_;
  std::array<Sample, 3> samples_{};
  std::size_t nextSample_ = 0;
  std::uint64_t sampleTime_ = 0;
  bool moving_ = false;
  bool collision_ = false;
};
} // namespace dnx
