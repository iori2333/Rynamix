#pragma once
#include "dnx/animation_scene.h"

namespace dnx {
struct GameplayTheme;
enum class EndingKind { None, AllPerfect, FullCombo, Cleared, Failed };
class GameplayEnding {
public:
  void load(Renderer &renderer, const GameplayTheme &theme);
  void reset();
  void begin(EndingKind kind);
  bool active() const { return kind_ != EndingKind::None; }
  bool update(double dt, bool musicFinished = true);
  bool failed() const { return kind_ == EndingKind::Failed; }
  double failureDuration() const { return failed_.clip().duration(); }
  void draw(Renderer &renderer);

private:
  EndingKind kind_ = EndingKind::None;
  AnimationPlayer player_;
  AnimationScene ap_, fc_, failed_;
  AnimationScene *current();
};
} // namespace dnx
