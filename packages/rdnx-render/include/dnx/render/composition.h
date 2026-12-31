#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <dnx/render/animation.h>
#include <dnx/render/canvas.h>

namespace dnx::render {
struct AnimationContext {
  double elapsed = 0;
  std::optional<double> emitEnd;
  bool stopAtRelease = false;
  Point origin{};
  Point scale{1, 1};
  Point shapeScale{1, 1};
  float rotation = 0; // clockwise degrees
  float widthScale = 1;
  float widthFactor = 1;
  float opacity = 1;
  int particleStep = 1;
  unsigned seedBase = 0;
  std::string_view channel;

  static AnimationContext at(double time) {
    AnimationContext ctx;
    ctx.elapsed = time;
    return ctx;
  }

  AnimationContext &atOrigin(Point value) {
    origin = value;
    return *this;
  }
  AnimationContext &withScale(Point value) {
    scale = value;
    return *this;
  }
  AnimationContext &withScale(float value) {
    scale = {value, value};
    return *this;
  }
  AnimationContext &withRotation(float degrees) {
    rotation = degrees;
    return *this;
  }
  AnimationContext &withOpacity(float value) {
    opacity = value;
    return *this;
  }
  AnimationContext &withShapeScale(Point value) {
    shapeScale = value;
    return *this;
  }
  AnimationContext &withWidth(float factor, float scaleW = 1) {
    widthFactor = factor;
    widthScale = scaleW;
    return *this;
  }
  AnimationContext &withParticles(int step, unsigned seed = 0) {
    particleStep = step;
    seedBase = seed;
    return *this;
  }
  AnimationContext &withSeed(unsigned seed) {
    seedBase = seed;
    return *this;
  }
  AnimationContext &withEmitEnd(double end, bool stopOnRelease = false) {
    emitEnd = end;
    stopAtRelease = stopOnRelease;
    return *this;
  }
  AnimationContext &inChannel(std::string_view value) {
    channel = value;
    return *this;
  }
};

struct AnimationComposition {
  static constexpr int maxParticles = 4096;

  struct Mesh {
    std::span<const Point> vertices;
    std::size_t frames = 0;
    std::vector<Point> uv;
    std::vector<int> indices;
  };

  struct ParticleEmitter {
    enum class Shape { Point, Box, Ring, Rect };

    TextureView texture;
    Shape shape = Shape::Point;
    std::array<float, 3> shapeSize{};
    std::array<float, 2> ringRadius{};
    bool outward = true;
    float randomDirection = 1;
    std::vector<Rect> exclude;

    AnimationTrack life = AnimationTrack::constant(1);
    AnimationTrack speed = AnimationTrack::constant(0);
    AnimationTrack size = AnimationTrack::constant(32);
    AnimationTrack sizeOverLife = AnimationTrack::constant(1);
    AnimationTrack angle = AnimationTrack::constant(0); // degrees
    AnimationTrack spin = AnimationTrack::constant(0);  // degrees/sec
    AnimationTrack alpha = AnimationTrack::constant(1);
    ColorTrack tint = ColorTrack::constant({1, 1, 1, 1});
    ColorTrack color = ColorTrack::constant({1, 1, 1, 1});

    std::array<float, 2> direction{0, 360}; // degrees clockwise from +X
    std::optional<std::array<float, 4>> quaternion;
    bool use3D = false;

    bool hasVelocity = false;
    bool worldVelocity = false;
    std::array<AnimationTrack, 3> velocity{AnimationTrack::constant(0),
                                           AnimationTrack::constant(0),
                                           AnimationTrack::constant(0)};

    bool hasLimit = false;
    bool separateLimit = false;
    AnimationTrack speedLimit = AnimationTrack::constant(0);
    std::array<AnimationTrack, 3> axisLimit{AnimationTrack::constant(0),
                                            AnimationTrack::constant(0),
                                            AnimationTrack::constant(0)};
    float drag = 0;
    float gravity = 0;

    float maxLife = 1;
    float burst = 0;
    float rate = 0;
    double onBeat = 0;
    double beatOffset = 0;
    float releaseDuration = 0;
    bool prewarm = false;
    bool scaleCountWithWidth = false;
    bool scaleShapeWithWidth = false;
    float referenceWidth = 0;
    Point offset{};
    unsigned seedOffset = 0;

    int burstCount(float widthFactor) const;
    float emissionRate(float widthFactor) const;
    void append(std::vector<Sprite> &batch, float age, double clipTime,
                unsigned seed, Point emitterOrigin, Point worldScale,
                Point shapeScale, float layerRotationDeg,
                Color parentColor) const;

  private:
    float scaledAmount(float amount, float widthFactor) const;
  };

  struct Layer {
    enum class Type { Group, Sprite, Sequence, Fill, Mesh, Particles };

    std::string id;
    std::string channel;
    Type type = Type::Sprite;
    int order = 0;
    BlendMode blend = BlendMode::Alpha;

    std::optional<std::array<double, 2>> timeWindow;
    AnimationTrack x = AnimationTrack::constant(0);
    AnimationTrack y = AnimationTrack::constant(0);
    AnimationTrack scaleX = AnimationTrack::constant(1);
    AnimationTrack scaleY = AnimationTrack::constant(1);
    AnimationTrack rotation = AnimationTrack::constant(0);
    AnimationTrack opacity = AnimationTrack::constant(1);
    ColorTrack color = ColorTrack::constant({1, 1, 1, 1});

    // Sprite / Sequence / Fill / Mesh payload
    TextureView texture;
    std::vector<TextureView> frames;
    double fps = 0;
    AnimationTrack frame = AnimationTrack::constant(0);
    Point size{};
    Point pivot{.5f, .5f};
    bool scaleWithWidth = false;
    std::optional<std::size_t> mesh;

    // Group children
    std::vector<Layer> children;

    // Particles payload
    std::optional<ParticleEmitter> particles;
  };

  struct Meta {
    std::optional<Color> textColor;
    float textWhiteMix = 0;
  };

  double duration = 0; // 0 = continuous / unbounded
  bool loop = false;
  double bpm = 0;
  Point spaceSize{};
  float referenceWidth = 0;
  float referenceSize = 0;
  AnimationTrack opacity = AnimationTrack::constant(1);
  Meta meta;
  std::vector<Layer> layers;
  std::vector<Mesh> meshes;

  double localTime(double elapsed) const;
  float maxParticleLife() const;
  float maxReleaseDuration() const;
  bool hasBurst(float widthFactor = 1) const;
  bool isFinished(double elapsed) const;
};

class CompositionRenderer {
public:
  class BatchScope {
  public:
    BatchScope(CompositionRenderer &renderer, Canvas &canvas)
        : renderer_(renderer), canvas_(canvas) {
      renderer_.beginBatch();
    }
    ~BatchScope() { renderer_.endBatch(canvas_); }
    BatchScope(const BatchScope &) = delete;
    BatchScope &operator=(const BatchScope &) = delete;

  private:
    CompositionRenderer &renderer_;
    Canvas &canvas_;
  };

  [[nodiscard]] BatchScope batch(Canvas &canvas) {
    return BatchScope(*this, canvas);
  }
  void draw(Canvas &canvas, const AnimationComposition &composition,
            const AnimationContext &context = {});
  void draw(Canvas &canvas, const AnimationComposition &composition,
            double elapsed, float opacity = 1.f);
  void warm(Canvas &canvas, const AnimationComposition &composition,
            const AnimationContext &context = {});

private:
  struct TransformState {
    Point origin{};
    Point scale{1, 1};
    float rotation = 0;
    Color color{1, 1, 1, 1};
  };

  void beginBatch();
  void endBatch(Canvas &canvas);
  void flushBatch(Canvas &canvas);
  void prepareBatch(Canvas &canvas, const TextureView &texture,
                    BlendMode blend);
  void drawLayers(Canvas &canvas, const AnimationComposition &comp,
                  std::span<const AnimationComposition::Layer> layers,
                  const TransformState &parent, double time, double clipTime,
                  const AnimationContext &ctx);
  void drawParticles(Canvas &canvas, const AnimationComposition &comp,
                     const AnimationComposition::Layer &layer,
                     const TransformState &parent, double time, double clipTime,
                     const AnimationContext &ctx);
  void warmLayers(Canvas &canvas,
                  std::span<const AnimationComposition::Layer> layers,
                  const AnimationContext &ctx);

  std::vector<Vertex> vertices_;
  std::vector<Sprite> sprites_;
  int batchDepth_ = 0;
  TextureView batchTexture_{};
  BlendMode batchBlend_ = BlendMode::Alpha;
};
} // namespace dnx::render
