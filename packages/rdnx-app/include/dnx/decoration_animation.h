#pragma once

#include "dnx/decoration.h"
#include <span>

namespace dnx {
struct DecorationSprite {
  const ResourceId *image;
  float opacity;
  bool additive;
};
using DecorationQuad = std::array<float, 6>;
struct DecorationAnchors {
  std::array<float, 3> title{0, -190, -10};
  std::array<float, 3> background{0, 0, 10};
};

class DecorationAnimation {
public:
  DecorationAnimation();
  ~DecorationAnimation();
  void load(const DecorationEntry &entry);
  void update(double seconds, bool moving = false, bool edge = false);
  std::span<const DecorationSprite> sprites() const;
  DecorationAnchors anchors() const;
  const DecorationQuad *quad(const ResourceId &image) const;

private:
  struct Data;
  std::unique_ptr<Data> data_;
};
} // namespace dnx
