#pragma once
#include "dnx/render.h"
#include <vector>

namespace dnx {
enum class EndingKind { None, AllPerfect, FullCombo, Cleared, Failed };
class GameplayEnding {
public:
  void load(Renderer &renderer);
  void reset();
  void begin(EndingKind kind);
  bool active() const { return kind_ != EndingKind::None; }
  bool update(double dt, bool musicFinished = true);
  bool failed() const { return kind_ == EndingKind::Failed; }
  static constexpr double successDuration = 3.2;
  static constexpr double failedDuration = 1.8;
  void draw(Renderer &renderer);

private:
  struct Mesh {
    Texture texture, perfectTexture;
    std::vector<SDL_Vertex> vertices, perfectVertices;
    std::vector<int> indices, perfectIndices;
    bool lettering = false;
  };
  struct ComboFrame {
    std::vector<std::vector<SDL_FPoint>> points, perfectPoints;
    std::vector<float> alpha;
    float dark;
  };
  struct Sprite {
    Texture texture;
    Point size, pivot;
    bool banner;
  };
  struct SpriteFrame {
    float x, y, sx, sy, alpha;
  };
  EndingKind kind_ = EndingKind::None;
  double elapsed_ = 0;
  double comboDuration_ = 0, failureDuration_ = 0;
  float comboRate_ = 0, failureRate_ = 0;
  Texture failureTitle_;
  Point failureTitleSize_;
  float failureBannerScale_ = 1;
  std::vector<Mesh> meshes_;
  std::vector<ComboFrame> comboFrames_;
  std::vector<Sprite> sprites_;
  std::vector<std::vector<SpriteFrame>> failureFrames_;
};
} // namespace dnx
