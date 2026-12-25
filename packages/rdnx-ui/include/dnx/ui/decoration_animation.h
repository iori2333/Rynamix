#pragma once

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <dnx/render/animation.h>
#include <dnx/render/canvas.h>

namespace dnx::ui::decoration {
struct SpriteClip {
  std::vector<std::size_t> images;
  render::AnimationClip timeline;
  render::AnimationTrack opacity = render::AnimationTrack::constant(1);
};

struct Condition {
  std::string parameter;
  enum class Comparison { Flag, Equal, Greater, Less, Different };
  Comparison op;
  double expected;
};

struct Transition {
  std::vector<std::string> targets;
  std::optional<double> at;
  std::vector<Condition> conditions;
  double blend = 0;
  bool blendInCycles = false;
  bool self = true;
  bool usesCollision = false;
};

struct Action {
  SpriteClip sprites;
  std::vector<Transition> transitions;
  std::array<Transition, 3> events;
  Transition next;
  std::unordered_map<std::string, std::array<int, 2>> random;
  std::vector<int> cycles;
  Transition after;
  std::string trigger;
  double speed = 1;
  double duration() const { return sprites.timeline.duration(); }
};

struct Layer {
  std::unordered_map<std::string, Action> actions;
  std::vector<Transition> transitions;
  std::vector<std::string> starts;
  float weight = 1;
  render::BlendMode blend = render::BlendMode::Alpha;
};

struct Sprite {
  std::size_t image;
  float opacity;
  render::BlendMode blend;
};

class Animation {
public:
  Animation(std::vector<Layer> layers, std::optional<std::size_t> fallback);
  ~Animation();
  void update(double seconds, bool moving = false, bool edge = false);
  std::span<const Sprite> sprites() const;

private:
  struct Data;
  std::unique_ptr<Data> data_;
};
} // namespace dnx::ui::decoration
