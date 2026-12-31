#include <algorithm>
#include <format>
#include <utility>

#include <dnx/app_state.h>
#include <dnx/platform.h>
#include <dnx/stage_gameplay.h>
#include "diagnostics/trace.h"

namespace dnx {
void GameplayStage::prepareVisuals(const Theme &theme) {
  if (loadedTheme_ == theme.id ||
      (visualsTask_.valid() && pendingTheme_ == theme.id)) {
    return;
  }
  pendingTheme_ = theme.id;
  visualsTask_.start([theme] { return ThemeBatch::gameplay(theme); });
}

void GameplayStage::loadVisuals(AppState &st, const Theme &theme) {
  ThemeLoader loader(st.render, theme,
                     visualsTask_.valid() && pendingTheme_ == theme.id
                         ? visualsTask_.get()
                         : ThemeBatch{});
  if (loadedTheme_ == theme.id) {
    assets_.loadNotes(loader, playfield_.needsChordTextures());
    return;
  }
  PlayfieldAssets assets;
  assets.loadField(loader);
  assets.loadNotes(loader, playfield_.needsChordTextures());
  assets.loadHits(loader);
  EndingAssets ending;
  ending.load(loader);
  assets_ = std::move(assets);
  ending_ = std::move(ending);
  loadedTheme_ = theme.id;
}

void GameplayStage::enter(AppState &st, UiAssets &assets) {
  const auto &theme = st.theme();
  playfield_.prepare(st.session.chart(),
                     st.tutorial || st.settings.chordHighlight);
  loadVisuals(st, theme);
  playfield_.prepareHits(st.render.canvas(), st.session.chart(),
                         assets_.visuals().hits, st.settings.particleDetail);
  hud_.load(st.render, theme, assets);
  hud_.enter(st);

  const auto &options = st.gameOptions();
  const bool bleed = !st.tutorial && options.bleed;
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character =
      bleed && options.characterHealth
          ? selectedDecoration(st.library.decorations[slot],
                               st.settings.decorations.paths[slot])
          : nullptr;

  const auto &chart = st.session.chart();
  st.session.start({.autoplay = st.effectiveAutoplayOptions(),
                    .bleed = bleed,
                    .health = character ? character->health : HealthModifiers{},
                    .initialHealth = st.rankHealth,
                    .rate = st.gameRate(),
                    .audioOffsetSeconds = st.settings.audioOffsetMs * 1e-3,
                    .tutorial = st.tutorial.has_value(),
                    .record = !st.replay && !st.replayChart.songKey.empty(),
                    .durations = ending_.durations()});

  resetPresentation(st);

  const auto tr = st.settings.texts();
  const auto title =
      st.tutorial
          ? tr.format(TextId::TutorialWindowTitle, chart.songName)
          : tr.format(TextId::GameplayWindowTitle, chart.songName,
                      difficultyDisplayName(chart.difficulty, tr), chart.level);
  SDL_SetWindowTitle(st.render.window(), title.c_str());
}

void GameplayStage::restart(AppState &st) {
  st.audio.stop();
  st.session.restart();
  resetPresentation(st);
}

void GameplayStage::resetPresentation(AppState &st) {
  RDNX_TRACE(timing.reset());
  const auto &chart = st.session.chart();
  hud_.reset();
  recording_.reset();
  if (st.audio.isLoaded()) {
    st.audio.seek(audioSeconds(st.session.nowBars(), chart));
  }
  playfield_.seek(st.session, st.settings.scrollSpeed);
  if (st.session.recording()) {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    recording_.emplace();
    recording_->data.chart = st.replayChart;
    recording_->data.chartSignature = replayChartSignature(chart);
    recording_->summary.playedAt =
        std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
    recording_->summary.judgeMode = st.gameOptions().judgeMode;
  }
}

void GameplayStage::seek(AppState &st, double bars) {
  hud_.cancel();
  recording_.reset();
  st.session.seek(bars);
  const auto &chart = st.session.chart();
  if (st.audio.isLoaded()) {
    st.audio.seek(
        std::max(0.0, audioSeconds(bars, chart) +
                          st.settings.audioOffsetMs * 1e-3 * st.gameRate()));
  }
  playfield_.seek(st.session, st.settings.scrollSpeed);
}

std::optional<Replay> GameplayStage::takeReplay(game::RunResult &result) {
  auto replay = std::exchange(recording_, std::nullopt);
  if (!replay || result.recording.empty()) {
    return std::nullopt;
  }
  replay->data.frames = std::move(result.recording);
  const auto &score = result.score;
  replay->summary.result = {score.value(), score.perfect, score.good,
                            score.miss, score.grade()};
  return replay;
}

bool GameplayStage::update(AppState &st, const PointerFrame &input,
                           bool interactive, double dt) {
  auto &session = st.session;

  if (!st.chartLoaded) {
    return false;
  }

  game::FrameInput frame{input,       dt, platform::ticks().count(),
                         interactive, {}, {}};

  if (st.audio.isLoaded()) {
    frame.audio = {st.audio.position(), st.audio.duration(),
                   st.audio.isPlaying()};
  }

  if (st.replay) {
    frame.playback = st.replay->frames;
  }

  const bool advancing = session.playing() || session.ending().active();
  RDNX_TRACE(timing.setup());
  const auto output = session.step(frame);
  RDNX_TRACE(timing.session());

  if (advancing) {
    playfield_.update(session, dt, st.settings.scrollSpeed);
  }

  for (const auto &hit : output.hits) {
    st.audio.playHitSound(hit.type, hit.result);
  }

  if (output.fadeOut) {
    st.audio.fadeOut(*output.fadeOut);
  }

  if (output.playFailure) {
    st.audio.playFailureSound();
  }

  RDNX_TRACE(timing.effects());
  return output.finished;
}

bool GameplayStage::consume(AppState &st, const PointerFrame::Event &event) {
  if (!st.chartLoaded || st.session.preparing() ||
      st.session.ending().active()) {
    return true;
  }
  return hud_.consume(st, event);
}

ui::HudAction GameplayStage::draw(AppState &st, float seconds) {
  auto &r = st.render;
  if (!st.chartLoaded) {
    return ui::HudAction::None;
  }
  const auto &session = st.session;
  RDNX_TRACE(timing.target());
  playfield_.draw(r.canvas(), session, assets_.visuals(), ending_.clips(),
                  {.scrollSpeed = st.settings.scrollSpeed,
                   .accel = !st.tutorial && st.gameOptions().accel,
                   .apFcIndicator = st.settings.apFcIndicator,
                   .showMeasureGuides = st.settings.showMeasureGuides,
                   .chainCenterPattern = st.settings.chainCenterPattern,
                   .particleDetail = st.settings.particleDetail});
  RDNX_TRACE(timing.field());
  if (session.ending().active()) {
    hud_.cancel();
  }
  if (session.ending().failed()) {
    return ui::HudAction::None;
  }
  hud_.draw(r, hud_.view(st), seconds);
  return hud_.takeAction();
}
} // namespace dnx
