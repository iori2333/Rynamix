#include "dnx/game/playfield_renderer.h"
#include <algorithm>

namespace dnx::game {
void PlayfieldRenderer::prepare(const Chart &chart, bool chordCue) {
  highlights_ = chordCue ? chordHighlights(chart) : ChordHighlights{};
  for (auto side : noteSides)
    notes_.prepareLane(side, notesFor(chart, side));
  notes_.prepareMeasureGuides(chart);
}
bool PlayfieldRenderer::needsChordTextures() const {
  return std::ranges::any_of(highlights_,
                             [](const auto &side) { return !side.empty(); });
}
void PlayfieldRenderer::seek(const Session &session, float scrollSpeed) {
  field_.seek(session.chart(), session.nowBars(), scrollSpeed);
}
void PlayfieldRenderer::update(const Session &session, double dt,
                               float scrollSpeed) {
  field_.update(session.chart(), session.nowBars(), dt, scrollSpeed);
}

void PlayfieldRenderer::draw(render::Canvas &canvas, const Session &session,
                             const FieldLayout &layout,
                             const PlayfieldVisuals &visuals,
                             const FieldAnimations &animations,
                             EndingClips endings, PlayfieldOptions options) {
  const auto &chart = session.chart();
  const auto &judgments = session.judgments();
  const auto timing =
      scrollTiming(options.scrollSpeed, chart.barPerMin, options.accel);
  const double visualBars = session.visualBars(timing);
  field_.draw(canvas, visuals.field, animations, layout, chart, visualBars,
              judgments.score().worstJudgment(), options.apFcIndicator);
  if (!session.preparing() && options.showMeasureGuides)
    notes_.drawMeasureGuides(canvas, layout, visuals.field.edges, chart,
                             session.nowBars(), timing, session.lastNoteBars());

  const auto eachLane = [&](auto draw) {
    draw(NoteSide::Center, RegionType::None);
    if (chart.leftRegion != RegionType::None)
      draw(NoteSide::Left, chart.leftRegion);
    if (chart.rightRegion != RegionType::None)
      draw(NoteSide::Right, chart.rightRegion);
  };
  for (const auto layer : {NoteLayer::Hold, NoteLayer::Regular}) {
    eachLane([&](NoteSide side, RegionType) {
      notes_.draw(canvas, visuals.notes, notesFor(chart, side), side, layout,
                  visualBars, session.windows().perfect, timing,
                  chart.barPerMin, judgments.track(side), layer, session.rate(),
                  options.chainCenterPattern,
                  highlights_[static_cast<std::size_t>(side)]);
    });
  }
  const auto effects = [&](HitEffectLayer layer) {
    if (session.preparing())
      return;
    eachLane([&](NoteSide side, RegionType region) {
      effects_.draw(canvas, visuals.hits, notesFor(chart, side), side, region,
                    layout, session.nowBars(), chart.barDurationSeconds(),
                    session.rate(), judgments.track(side), layer,
                    options.particleDetail);
    });
  };
  effects(HitEffectLayer::Flash);
  field_.drawSliders(canvas, visuals.field, layout, chart, SliderLayer::Frame,
                     session.mixer().positions);
  effects(HitEffectLayer::Particles);
  field_.drawSliders(canvas, visuals.field, layout, chart, SliderLayer::Body,
                     session.mixer().positions);
  if (session.ending().active())
    ending_.draw(canvas, endings, session.ending());
}
} // namespace dnx::game
