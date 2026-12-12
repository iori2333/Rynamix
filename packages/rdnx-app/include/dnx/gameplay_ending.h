#pragma once
#include "dnx/bga_video.h"
#include <optional>

namespace dnx {
struct GameplayTheme;
enum class EndingKind { None, AllPerfect, FullCombo, Cleared, Failed };
class GameplayEnding {
public:
  void load(Renderer &renderer, const GameplayTheme &theme);
  void preload(Renderer &renderer, EndingKind kind);
  void releaseVideo();
  void reset();
  void begin(EndingKind kind);
  bool active() const { return kind_ != EndingKind::None; }
  bool update(double dt, bool musicFinished = true);
  bool failed() const { return kind_ == EndingKind::Failed; }
  static constexpr double successDuration = 3.2;
  static constexpr double failedDuration = 2.4;
  void draw(Renderer &renderer);

private:
  struct Clip {
    ResourceId source;
    Texture fallback;
  };
  const Clip *clip(EndingKind kind) const;
  double duration() const;
  Clip allPerfect_, fullCombo_, failure_;
  EndingKind kind_ = EndingKind::None;
  double elapsed_ = 0;
  BgaVideo video_;
  std::optional<double> fallbackSince_;
};
} // namespace dnx
