#pragma once

#include <array>
#include <optional>

#include <dnx/ui/component.h>

namespace dnx::ui {
using DecorationQuad = std::array<float, 6>;

struct DecorationAnchors {
  std::array<float, 3> title{0, 190, -10};
  std::array<float, 3> background{0, 0, 10};
};

class DecorationMotion {
public:
  static constexpr float displayScale = .8f;
  DecorationMotion();
  explicit DecorationMotion(Rect bounds);
  bool process(Drag phase, Point point, std::uint64_t timestamp);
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

  void drag(Point point, std::uint64_t timestamp);

  Point origin_;
  Point minimum_;
  Point maximum_;
  Point velocity_{};
  Point pointer_{};
  bool grabbed_ = false;
  std::array<Sample, 3> samples_{};
  std::size_t nextSample_ = 0;
  std::uint64_t sampleTime_ = 0;
  bool moving_ = false;
  bool collision_ = false;
};

class DecorationView {
public:
  struct Sprite {
    render::TextureView image;
    std::optional<DecorationQuad> transform;
    float opacity;
    render::BlendMode blend;
  };

  struct Part {
    std::vector<Sprite> sprites;
    float opacity = 1;
  };

  Point origin;
  DecorationAnchors anchors;
  Part character, background, foreground, title;
  void draw(render::Canvas &, float opacity) const;
};
} // namespace dnx::ui
