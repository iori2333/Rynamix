#pragma once

#include "dnx/judgment.h"
#include "dnx/render.h"
#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace dnx {
class BgaMeshScene;
class BgaParticles;

enum class BgaInterpolation { Linear, Step, Hermite };
struct BgaKey {
  double time;
  float value;
  float incoming = 0, outgoing = 0;
  BgaInterpolation interpolation = BgaInterpolation::Linear;
};
struct BgaCurve {
  std::vector<BgaKey> keys;
  std::vector<float> samples;
  double rate = 0;
  float sample(double time) const;
};

class Bga {
public:
  void load(Renderer &renderer, const ResourceId &file);
  void draw(Renderer &renderer, double bars, double seconds,
            double audioBars = 0,
            std::span<const JudgmentEvent> events = {}) const;
  void clear();

private:
  enum Property {
    X,
    Y,
    Z,
    ScaleX,
    ScaleY,
    Rotation,
    Red,
    Green,
    Blue,
    Alpha,
    Visible,
    ScaleZ,
    RotationX,
    RotationY,
    RotationZ,
    QuaternionX,
    QuaternionY,
    QuaternionZ,
    QuaternionW,
    PropertyCount
  };
  struct Track {
    enum class Clock { Inherit, Bars, Seconds, AudioBars };
    Property property;
    std::shared_ptr<const BgaCurve> curve;
    float scale = 1, offset = 0;
    Clock clock = Clock::Inherit;
    double speed = 1, loop = 0;
    std::optional<double> start;
  };
  struct Stars {
    struct Particle {
      std::int64_t index = -1;
      Point direction;
      float radial, radius, length, size, sizeMix, spin;
    };
    float rate, lifetime, speed, radius, coneAngle, length, prewarm;
    std::array<float, 2> size, spin;
    BgaCurve sizeMin, sizeMax;
    std::uint32_t seed;
    mutable std::vector<Particle> particles;
  };
  struct Node {
    std::array<float, PropertyCount> pose;
    std::vector<Track> tracks;
    int parent;
    double loop;
    bool euler;
    bool audioBars;
  };
  struct ReactionChannel {
    int node;
    Property property;
    BgaCurve curve;
  };
  struct ReactionState {
    double duration, exit = 1, transition = 0;
    std::vector<ReactionChannel> channels;
  };
  struct Layer {
    std::shared_ptr<Texture> image;
    Point size, pivot;
    std::array<float, PropertyCount> pose;
    int order;
    double loop;
    bool additive;
    bool multiply = false;
    float colorMultiplier = 1;
    bool audioBars = false;
    std::vector<Track> tracks;
    std::optional<Stars> stars;
    std::shared_ptr<BgaParticles> particles;
    int node = -1;
    std::vector<std::array<float, 3>> vertices;
    std::vector<Point> uv;
    std::vector<int> indices;
  };
  static void drawStars(Renderer &renderer, const Layer &layer,
                        const std::array<float, PropertyCount> &pose,
                        double seconds);
  std::vector<Layer> layers_;
  std::vector<Node> nodes_;
  std::vector<ReactionState> reactions_;
  bool bars_ = true;
  double barRate_ = 1;
  std::shared_ptr<BgaMeshScene> meshScene_;
};

} // namespace dnx
