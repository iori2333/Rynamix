#include "dnx/stage_gameplay.h"
#include "dnx/app_state.h"
#include "dnx/platform.h"
#include <format>
#include <utility>

namespace dnx {
void GameplayStage::loadVisuals(AppState &st, const GameplayTheme &theme) {
  if (loadedTheme_ == theme.id) {
    assets_.loadNotes(st.render, theme, playfield_.needsChordTextures());
    return;
  }
  if (!loadedTheme_)
    animations_ = loadFieldAnimations();
  PlayfieldAssets assets;
  assets.loadField(st.render, theme, st.layout);
  assets.loadNotes(st.render, theme, playfield_.needsChordTextures());
  assets.loadHits(st.render, theme);
  GameplayEnding ending;
  ending.load(st.render, theme);
  GameplayHud hud;
  hud.load(st.render, theme);
  assets_ = std::move(assets);
  ending_ = std::move(ending);
  hud_ = std::move(hud);
  loadedTheme_ = theme.id;
}
void GameplayStage::enter(AppState &st) {
  const auto &theme = st.theme();
  playfield_.prepare(st.session.chart(),
                     st.settings.chordHighlight && !st.tutorial);
  loadVisuals(st, theme);
  const auto &options = st.gameOptions();
  const bool bleed = !st.tutorial && options.bleed;
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character =
      bleed && options.characterHealth
          ? selectedDecoration(st.library.decorations[slot],
                               st.settings.decorations.paths[slot])
          : nullptr;
  const auto &chart = st.session.chart();
  st.session.start({.pianoWidth = st.layout.pianoWidth,
                    .autoplay = st.effectiveAutoplayOptions(),
                    .bleed = bleed,
                    .health = character ? character->health : HealthModifiers{},
                    .initialHealth = st.rankHealth,
                    .rate = st.gameRate(),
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
  recording_.reset();
  st.session.seek(bars);
  const auto &chart = st.session.chart();
  if (st.audio.isLoaded())
    st.audio.seek(audioSeconds(bars, chart));
  playfield_.seek(st.session, st.settings.scrollSpeed);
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
  game::FrameInput frame{input,       dt, platform::ticks().count(),
                         interactive, {}, {}};
  if (st.audio.isLoaded())
    frame.audio = {st.audio.position(), st.audio.duration(),
                   st.audio.isPlaying()};
  if (st.replay)
    frame.playback = st.replay->frames;
  const bool advancing = session.playing() || session.ending().active();
  const auto output = session.step(frame);
  if (advancing)
    playfield_.update(session, dt, st.settings.scrollSpeed);
  for (auto hit : output.hits)
    st.audio.playHitSound(hit);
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
  const auto &judgments = session.judgments();
  playfield_.draw(r.canvas(), session, st.layout, assets_.visuals(),
                  animations_, ending_.clips(),
                  {.scrollSpeed = st.settings.scrollSpeed,
                   .accel = !st.tutorial && st.gameOptions().accel,
                   .apFcIndicator = st.settings.apFcIndicator,
                   .showMeasureGuides = st.settings.showMeasureGuides,
                   .chainCenterPattern = st.settings.chainCenterPattern,
                   .particleDetail = st.settings.particleDetail});
  if (session.ending().failed())
    return GameplayAction::None;
  const bool interactive = !session.preparing() && !session.ending().active();
  const auto action = hud_.draw(st, judgments.score(), judgments.health(),
                                judgments.combo(), interactive);
  return session.ending().active() ? GameplayAction::None : action;
}
} // namespace dnx
