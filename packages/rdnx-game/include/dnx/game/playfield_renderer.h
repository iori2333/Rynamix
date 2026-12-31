#pragma once

#include <array>
#include <optional>
#include <span>
#include <vector>

#include <dnx/game/playfield_visuals.h>
#include <dnx/game/presentation.h>

namespace dnx::game {
class Session;

enum class SliderLayer { Frame, Body };

class FieldRenderer {
public:
  void update(const Chart &chart, double now, double dt, float scrollSpeed);
  void seek(const Chart &chart, double now, float scrollSpeed);
  void draw(render::Canvas &renderer, const FieldVisuals &field,
            const Chart &chart, double now, Judgment judgment,
            bool apFcIndicator = true, float scrollSpeed = 1.f) const;
  void drawSliders(render::Canvas &renderer, const FieldVisuals &field,
                   const Chart &chart, SliderLayer layer,
                   std::array<float, 2> positions, double now = 0.0,
                   float scrollSpeed = 1.f) const;

private:
  class SideCue {
  public:
    void reset(std::span<const Note> notes, double now, double lead);
    void update(std::span<const Note> notes, double now, double dt,
                double lead);
    bool dark() const;

  private:
    std::size_t cursor_ = 0;
    double lastSpawn_ = -10;
    static constexpr double interval = 7. / 60;
    static constexpr double duration = 6 * interval;
    double elapsed_ = duration;
  };

  std::array<SideCue, 2> cues_;
};

enum class NoteLayer { Hold, Regular };

class NoteRenderer {
public:
  // Prepare once per chart. Draw with the same lane and its judgment array.
  void prepareLane(NoteSide side, std::span<const Note> notes,
                   std::span<const std::uint8_t> highlights = {});
  void prepareMeasureGuides(const Chart &chart);
  void drawMeasureGuides(render::Canvas &renderer, LineEdges edges,
                         const Chart &chart, double now, ScrollTiming timing,
                         double lastNote) const;
  void beginLayer() const;
  void append(const NoteVisuals &visuals, std::span<const Note> notes,
              NoteSide side, double now, float perfectWindow,
              ScrollTiming timing, float barPerMin,
              std::span<const NoteJudgment> judgments, NoteLayer layer,
              double playbackRate, bool chainCenterPattern,
              std::span<const std::uint8_t> highlights) const;
  void flushLayer(render::Canvas &renderer, const NoteVisuals &visuals,
                  NoteLayer layer) const;
  void draw(render::Canvas &renderer, const NoteVisuals &visuals,
            std::span<const Note> notes, NoteSide side, double now,
            float perfectWindow, ScrollTiming timing, float barPerMin,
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

  struct BatchSlot {
    std::vector<render::Vertex> vertices;
  };

  struct HoldRect {
    float a0, a1, b0, b1;
    float u0, u1, v0, v1;
    render::Color color;
    std::uint8_t slot = 0;
    std::uint8_t priority = 0;
  };

  struct HoldScratch {
    std::vector<HoldRect> patterns;
    std::vector<HoldRect> chordFills;
    std::vector<HoldRect> leftRails;
    std::vector<HoldRect> rightRails;
    std::vector<float> aCoords;
    std::vector<float> bCoords;
    std::vector<std::size_t> stripIndices;
    std::vector<std::size_t> cellIndices;
  };

  std::array<std::array<Layer, 2>, 3> lanes_;
  std::vector<double> measureGuideTimes_;
  mutable std::array<BatchSlot, 16> batches_;
  mutable HoldScratch holdScratch_;
};

enum class HitEffectLayer { Flash, Particles };

class HitEffects {
public:
  void prepareChart(const Chart &chart);
  void prepare(render::Canvas &, const Chart &, const HitVisuals &,
               ParticleDetail);
  [[nodiscard]] render::CompositionRenderer::BatchScope
  batch(render::Canvas &canvas) const {
    return renderer_.batch(canvas);
  }
  void draw(render::Canvas &renderer, const HitVisuals &visuals,
            std::span<const Note> notes, NoteSide side,
            std::optional<float> mixerY, double now, double barTime,
            double rate, std::span<const NoteJudgment> judgments,
            HitEffectLayer layer, ParticleDetail detail = ParticleDetail::More,
            const Chart *chart = nullptr) const;

private:
  struct Block {
    std::size_t first, count;
    float minTime, maxTime;
  };

  struct HoldPair {
    std::size_t head, tail;
  };

  struct HoldBlock {
    std::size_t first, count;
    float minStart, maxEnd;
  };

  struct Lane {
    const Note *noteData = nullptr;
    std::size_t noteCount = 0;
    std::vector<Block> blocks;
    std::vector<HoldPair> holds;
    std::vector<HoldBlock> holdBlocks;
  };

  std::array<Lane, 3> lanes_;
  mutable render::CompositionRenderer renderer_;
};

struct PlayfieldOptions {
  float scrollSpeed = 1;
  bool accel = false;
  bool apFcIndicator = true;
  bool showMeasureGuides = false;
  bool chainCenterPattern = true;
  ParticleDetail particleDetail = ParticleDetail::More;
};

class PlayfieldRenderer {
public:
  void prepare(const Chart &chart, bool chordCue);
  bool needsChordTextures() const;

  void prepareHits(render::Canvas &canvas, const Chart &chart,
                   const HitVisuals &hits, ParticleDetail detail) {
    effects_.prepare(canvas, chart, hits, detail);
  }

  void seek(const Session &session, float scrollSpeed);
  void update(const Session &session, double dt, float scrollSpeed);
  void draw(render::Canvas &canvas, const Session &session,
            const PlayfieldVisuals &visuals, EndingClips endings,
            PlayfieldOptions options);

private:
  NoteRenderer notes_;
  FieldRenderer field_;
  HitEffects effects_;
  EndingRenderer ending_;
  ChordHighlights highlights_;
};
} // namespace dnx::game
