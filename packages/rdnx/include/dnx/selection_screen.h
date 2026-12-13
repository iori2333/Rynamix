#pragma once

#include <dnx/decoration_assets.h>
#include <dnx/game_options.h>
#include <dnx/grade_assets.h>
#include <dnx/replay.h>
#include <dnx/ui/screens/selection.h>

namespace dnx {
struct AppState;

// Presentation data shared by the song and rank controllers.
class SelectionScreen {
public:
  SelectionScreen(ui::SelectionMode mode, ui::DecorationMotion &motion,
                  DecorationAssets &decoration);
  void stopMotion() { decoration_.stop(motion_); }
  bool processDecorationInput(const PointerFrame::Event &event, bool popupOpen);
  void prepare(AppState &, ui::ImageCache &, float seconds,
               float characterRate);
  void options(ui::SelectionDetail &, const GameOptions &, bool hasBga, Texts);
  void cycle(GameOptions &, std::size_t index) const;
  void score(ui::SelectionDetail &, ThemeLoader &, Texts, const ReplayScore &,
             JudgeMode);
  void replays(ui::SelectionDetail &, ThemeLoader &, Texts,
               std::span<const ReplaySummary>);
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
  ui::DecorationMotion &motion_;
  DecorationAssets &decoration_;
  std::vector<Option> options_;
  bool hasBga_ = false;
  GradeAssets grades_;
};
} // namespace dnx
