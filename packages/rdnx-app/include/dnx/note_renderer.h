#pragma once
#include "dnx/game/judgment.h"
#include "dnx/gameplay_theme.h"
#include "dnx/layout.h"
#include "dnx/render.h"
#include "dnx/render/animation.h"
#include <array>
#include <span>
#include <vector>

namespace dnx {
enum class NoteLayer { Hold, Regular };
class NoteRenderer {
public:
  void load(Renderer &renderer, const GameplayTheme &theme,
            bool chordCue = false);
  void prepareMeasureGuides(const Chart &chart);
  void drawMeasureGuides(Renderer &renderer, const Layout &layout,
                         LineEdges edges, const Chart &chart, double now,
                         ScrollTiming timing, double lastNote) const;
  void draw(Renderer &renderer, std::span<const Note> notes, NoteSide side,
            const Layout &layout, double now, float perfectWindow,
            ScrollTiming timing, float barPerMin,
            std::span<const NoteJudgment> judgments, NoteLayer layer,
            double playbackRate, bool chainCenterPattern,
            std::span<const std::uint8_t> highlights) const;

private:
  struct NoteStrip {
    Texture left, body, right;
  };
  NoteStrip tap_, tapChord_, chain_, holdHead_, holdTail_, holdChordHead_;
  std::array<Texture, 2> holdRails_, holdChordRails_;
  Texture chainEmblem_, holdPattern_, holdChordFill_;
  NoteStyle style_;
  render::AnimationClip piano_, sideTap_, sideChain_, sideHold_, exit_,
      holding_, holdMiss_;
  std::vector<double> measureGuideTimes_;
};
} // namespace dnx
