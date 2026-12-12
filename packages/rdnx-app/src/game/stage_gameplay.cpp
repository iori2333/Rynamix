#include "dnx/stage_gameplay.h"
#include "dnx/app_state.h"
#include "dnx/hit_sound.h"
#include <format>
#include <utility>

namespace dnx {
void GameplayStage::loadHud(AppState &st, const GameplayTheme &theme) {
  if (loadedTheme_ == theme.id) {
    return;
  }
  if (!loadedTheme_) {
    field_.loadAnimations();
  }
  ending_.load(st.render, theme);
  notes_ = {};
  field_.load(st.render, theme, st.layout);
  effects_.load(st.render, theme);
  hud_.load(st.render, theme);
  loadedTheme_ = theme.id;
}
void GameplayStage::enter(AppState &st) {
  const auto &theme = st.theme();
  loadHud(st, theme);
  const auto &options = st.gameOptions();
  const bool bleed = !st.tutorial && options.bleed;
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character =
      bleed && options.characterHealth
          ? selectedDecoration(st.library.decorations[slot],
                               st.settings.decorations.paths[slot])
          : nullptr;
  const auto &chart = st.session.chart();
  st.session.start({.pianoWidth = st.layout.pianoWidth(),
                    .autoplay = st.effectiveAutoplayOptions(),
                    .bleed = bleed,
                    .health = character ? character->health : HealthModifiers{},
                    .initialHealth = st.rankHealth,
                    .rate = st.gameRate(),
                    .tutorial = st.tutorial.has_value(),
                    .record = !st.replay && !st.replayChart.songKey.empty(),
                    .durations = ending_.durations()});
  chordHighlights_ = st.settings.chordHighlight && !st.tutorial
                         ? chordHighlights(chart)
                         : ChordHighlights{};
  notes_.load(st.render, theme,
              !chordHighlights_[0].empty() || !chordHighlights_[1].empty() ||
                  !chordHighlights_[2].empty());
  if (st.settings.showMeasureGuides) {
    notes_.prepareMeasureGuides(chart);
  }
  resetPresentation(st);
  const auto tr = st.settings.texts();
  const auto title =
      st.tutorial
          ? tr.format(TextId::TutorialWindowTitle, chart.songName)
          : tr.format(TextId::GameplayWindowTitle, chart.songName,
                      difficultyDisplayName(chart.difficulty, tr), chart.level);
  SDL_SetWindowTitle(SDL_GetRenderWindow(st.render.handle()), title.c_str());
}
void GameplayStage::restart(AppState &st) {
  st.session.restart();
  resetPresentation(st);
}

void GameplayStage::resetPresentation(AppState &st) {
  const auto &chart = st.session.chart();
  hud_.reset();
  recording_.reset();
  st.audio.stop();
  if (st.audio.isLoaded())
    st.audio.seek(audioSeconds(st.session.nowBars(), chart));
  field_.seek(chart, st.session.nowBars(), st.settings);
  if (st.session.recording()) {
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    recording_.emplace();
    recording_->data.chart = st.replayChart;
    recording_->data.chartSignature = replayChartSignature(chart);
    recording_->summary.playedAt = now / static_cast<SDL_Time>(SDL_NS_PER_MS);
    recording_->summary.judgeMode = st.gameOptions().judgeMode;
  }
}
void GameplayStage::seek(AppState &st, double bars) {
  recording_.reset();
  st.session.seek(bars);
  const auto &chart = st.session.chart();
  if (st.audio.isLoaded())
    st.audio.seek(audioSeconds(bars, chart));
  field_.seek(chart, bars, st.settings);
}

std::optional<Replay> GameplayStage::takeReplay(game::RunResult &result) {
  auto replay = std::exchange(recording_, std::nullopt);
  if (!replay || result.recording.empty())
    return std::nullopt;
  replay->data.frames = std::move(result.recording);
  const auto &score = result.score;
  replay->summary.result = {score.value(), score.perfect, score.good,
                            score.miss, score.grade()};
  return replay;
}

bool GameplayStage::update(AppState &st, const PointerFrame &input,
                           bool interactive, double dt) {
  auto &session = st.session;
  hud_.update(!session.playing() && !session.ending().active(), dt);
  if (!st.chartLoaded)
    return false;
  game::FrameInput frame{input, dt, SDL_GetTicksNS(), interactive, {}, {}};
  if (st.audio.isLoaded())
    frame.audio = {st.audio.position(), st.audio.duration(),
                   st.audio.isPlaying()};
  if (st.replay)
    frame.playback = st.replay->frames;
  const bool advancing = session.playing() || session.ending().active();
  const auto output = session.step(frame);
  if (advancing)
    field_.update(session.chart(), session.nowBars(), dt, st.settings);
  for (auto hit : output.hits)
    st.audio.hitSound().play(hit);
  if (output.fadeOut)
    st.audio.fadeOut(*output.fadeOut);
  if (output.playFailure)
    st.audio.playFailureSound();
  return output.finished;
}

GameplayAction GameplayStage::draw(AppState &st) {
  auto &r = st.render;
  if (!st.chartLoaded)
    return GameplayAction::None;
  const auto &session = st.session;
  const auto &chart = session.chart();
  const auto &judgments = session.judgments();
  const bool preparing = session.preparing();
  const auto timing = scrollTiming(st.settings.scrollSpeed, chart.barPerMin,
                                   !st.tutorial && st.gameOptions().accel);
  const double visualBars = session.visualBars(timing);

  field_.draw(r, st.layout, chart, visualBars,
              judgments.score().worstJudgment(), st.settings.apFcIndicator);

  const auto barTime = chart.barDurationSeconds();
  if (!preparing && st.settings.showMeasureGuides) {
    notes_.drawMeasureGuides(r, st.layout, field_.lineEdges(), chart,
                             session.nowBars(), timing, session.lastNoteBars());
  }
  const auto drawNotes = [&](NoteSide side, NoteLayer layer) {
    notes_.draw(r, notesFor(chart, side), side, st.layout, visualBars,
                session.windows().perfect, timing, chart.barPerMin,
                judgments.track(side), layer, session.rate(),
                st.settings.chainCenterPattern,
                chordHighlights_[static_cast<std::size_t>(side)]);
  };
  for (const auto layer : {NoteLayer::Hold, NoteLayer::Regular}) {
    drawNotes(NoteSide::Center, layer);
    if (chart.leftRegion != RegionType::None) {
      drawNotes(NoteSide::Left, layer);
    }
    if (chart.rightRegion != RegionType::None) {
      drawNotes(NoteSide::Right, layer);
    }
  }
  for (const auto layer : {HitEffectLayer::Flash, HitEffectLayer::Particles}) {
    if (layer == HitEffectLayer::Particles) {
      field_.drawSliders(r, st.layout, chart, SliderLayer::Frame,
                         session.mixer().positions);
    }
    if (preparing) {
      continue;
    }
    effects_.draw(r, chart.notes, NoteSide::Center, RegionType::None, st.layout,
                  session.nowBars(), barTime, session.rate(),
                  judgments.track(NoteSide::Center), layer,
                  st.settings.particleDetail);
    if (chart.leftRegion != RegionType::None) {
      effects_.draw(r, chart.notesLeft, NoteSide::Left, chart.leftRegion,
                    st.layout, session.nowBars(), barTime, session.rate(),
                    judgments.track(NoteSide::Left), layer,
                    st.settings.particleDetail);
    }
    if (chart.rightRegion != RegionType::None) {
      effects_.draw(r, chart.notesRight, NoteSide::Right, chart.rightRegion,
                    st.layout, session.nowBars(), barTime, session.rate(),
                    judgments.track(NoteSide::Right), layer,
                    st.settings.particleDetail);
    }
  }

  field_.drawSliders(r, st.layout, chart, SliderLayer::Body,
                     session.mixer().positions);
  if (session.ending().active()) {
    ending_.draw(r, session.ending());
    if (!session.ending().failed()) {
      hud_.draw(st, judgments.score(), judgments.health(), judgments.combo(),
                false);
    }
    return GameplayAction::None;
  }
  return hud_.draw(st, judgments.score(), judgments.health(), judgments.combo(),
                   !preparing);
}
} // namespace dnx
