#pragma once
#include "dnx/game/judgment.h"
#include "dnx/game/playfield_visuals.h"
#include "dnx/render/canvas.h"

namespace dnx::game {
enum class NoteLayer { Hold, Regular };
class NoteRenderer {
public:
  // Prepare once per chart. Draw with the same lane and its judgment array.
  void prepareLane(NoteSide side, std::span<const Note> notes);
  void prepareMeasureGuides(const Chart &chart);
  void drawMeasureGuides(render::Canvas &renderer, const FieldLayout &layout,
                         LineEdges edges, const Chart &chart, double now,
                         ScrollTiming timing, double lastNote) const;
  void draw(render::Canvas &renderer, const NoteVisuals &visuals,
            std::span<const Note> notes, NoteSide side,
            const FieldLayout &layout, double now, float perfectWindow,
            ScrollTiming timing, float barPerMin,
            std::span<const NoteJudgment> judgments, NoteLayer layer,
            double playbackRate, bool chainCenterPattern,
            std::span<const std::uint8_t> highlights) const;

private:
  struct Entry {
    std::size_t head, tail;
  };
  struct Block {
    std::size_t first, count;
    float start, end;
  };
  struct Layer {
    std::vector<Entry> entries;
    std::vector<Block> blocks;
  };
  std::array<std::array<Layer, 2>, 3> lanes_;
  std::vector<double> measureGuideTimes_;
};
} // namespace dnx::game
