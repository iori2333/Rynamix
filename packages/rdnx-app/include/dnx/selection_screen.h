#pragma once
#include "dnx/decoration_motion.h"
#include "dnx/decoration_view.h"
#include "dnx/game_options.h"
#include "dnx/grade_badge.h"
#include "dnx/replay.h"
#include "dnx/ui/screens/selection.h"

namespace dnx {
class Interface;
struct AppState;

// Presentation data shared by the song and rank controllers.
class SelectionScreen {
public:
  SelectionScreen(ui::SelectionMode mode, DecorationMotion &motion);
  bool processDecorationInput(const PointerFrame::Event &event, bool popupOpen);
  void drawDecoration(AppState &, float seconds, float characterRate,
                      float opacity);
  bool configure(AppState &, Interface &, ui::Context &);
  void options(ui::SelectionDetail &, const GameOptions &, bool hasBga, Texts);
  void cycle(GameOptions &, std::size_t index) const;
  void score(ui::SelectionDetail &, AppState &, const ReplayScore *, JudgeMode);
  void replays(ui::SelectionDetail &, Texts, std::span<const ReplaySummary>);
  std::size_t replayIndex(std::size_t row) const;
  void drawBadge(Renderer &, float opacity, float seconds);
  ui::SelectionPage page;

private:
  enum class Option {
    Background,
    Mirror,
    Narrow,
    Accel,
    Character,
    Bleed,
    Judge,
    Auto
  };
  ui::SelectionMode mode_;
  DecorationMotion &motion_;
  DecorationView decoration_;
  std::vector<Option> options_;
  bool hasBga_ = false;
  float scale_ = 0;
  Interface *interface_ = nullptr;
  GradeBadge badge_;
  bool showBadge_ = false;
  double elapsed_ = 0;
  std::size_t replayStart_ = 0;
};
} // namespace dnx
