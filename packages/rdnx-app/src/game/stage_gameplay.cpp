#include "dnx/stage_gameplay.h"
#include "dnx/app_state.h"
#include "dnx/hit_sound.h"
#include "dnx/resources.h"
#include <algorithm>
#include <format>
#include <ranges>
#include <span>

namespace dnx {
void GameplayStage::loadHud(AppState &st) {
  if (hudLoaded_) {
    return;
  }
  notes_.load(st.render);
  effects_.load(st.render);
  hud_.load(st.render);
  ending_.load(st.render);
  hudLoaded_ = true;
}
void GameplayStage::enter(AppState &st) {
  loadHud(st);
  field_.load(st.render);
  judgments_.reset(st.chart, st.windows,
                   st.tutorial ? AutoPlayOptions{}
                               : st.settings.gameOptions.autoplay,
                   !st.tutorial && st.settings.gameOptions.bleed);
  restart(st);
  const auto title =
      st.tutorial ? std::string("Rynamix - 基础教程")
                  : std::format("Rynamix - {} [{} {}]", st.chart.songName,
                                difficultyDisplayName(st.chart.difficulty),
                                st.chart.level);
  SDL_SetWindowTitle(SDL_GetRenderWindow(st.render.handle()), title.c_str());
}
void GameplayStage::restart(AppState &st) {
  ending_.reset();
  hud_.reset();
  audioFadeStarted_ = false;
  st.audio.stop();
  seek(st, st.chart.timeOffset);
}
void GameplayStage::seek(AppState &st, double bars) {
  st.nowBars = bars;
  field_.seek(st.chart, bars, st.settings);
  if (st.audio.isLoaded()) {
    st.audio.seek(audioSeconds(bars, st.chart));
  }
  judgments_.seek(bars);
}
void GameplayStage::beginEnding(AppState &st, EndingKind kind) {
  st.playing = false;
  ending_.begin(kind);
  if (kind == EndingKind::Failed) {
    st.audio.playFailureSound();
  }
}
void GameplayStage::preview(AppState &st, DevelopmentResult result) {
  ending_.reset();
  audioFadeStarted_ = false;
  judgments_.preview(result);
  const auto kind =
      result == DevelopmentResult::AllPerfect  ? EndingKind::AllPerfect
      : result == DevelopmentResult::FullCombo ? EndingKind::FullCombo
      : result == DevelopmentResult::Failed    ? EndingKind::Failed
                                               : EndingKind::Cleared;
  if (result == DevelopmentResult::Failed) {
    st.settings.gameOptions.bleed = true;
  } else {
    st.nowBars = st.chart.lastNoteTime() + 1;
  }
  const double target =
      result == DevelopmentResult::Failed
          ? st.audio.position()
          : std::max(0.0, st.audio.duration() -
                              (result == DevelopmentResult::Cleared
                                   ? .6
                                   : GameplayEnding::successDuration));
  st.audio.stop();
  st.audio.seek(target);
  beginEnding(st, kind);
  st.audio.play(false, .15);
}
bool GameplayStage::update(AppState &st, double dt) {
  hud_.update(!st.playing && !ending_.active(), dt);
  if (ending_.active()) {
    if (ending_.failed() && st.audio.isLoaded() && st.audio.isPlaying()) {
      st.nowBars = chartBars(st.audio.position(), st.chart);
    } else {
      st.nowBars += dt * st.chart.barPerMin / 60 * st.playbackRate;
    }
    field_.update(st.chart, st.nowBars, dt, st.settings);
    if (!ending_.failed() && st.audio.isPlaying() && !audioFadeStarted_) {
      const double remaining =
          (st.audio.duration() - st.audio.position()) / st.playbackRate;
      if (remaining <= .7) {
        st.audio.fadeOut(remaining);
        audioFadeStarted_ = true;
      }
    }
    const bool done =
        ending_.update(dt, !st.audio.isLoaded() || !st.audio.isPlaying());
    return done;
  }
  if (judgments_.failed()) {
    beginEnding(st, EndingKind::Failed);
    return false;
  }
  if (!st.chartLoaded || !st.playing) {
    return false;
  }
  if (st.audio.isLoaded()) {
    st.playing = st.audio.isPlaying();
    st.nowBars = chartBars(
        st.playing ? st.audio.position() : st.audio.duration(), st.chart);
    const double remaining =
        (st.audio.duration() - st.audio.position()) / st.playbackRate;
    if (st.playing && remaining <= .7 && !audioFadeStarted_) {
      st.audio.fadeOut(remaining);
      audioFadeStarted_ = true;
    }
  } else {
    st.nowBars += dt * st.chart.barPerMin / 60.0 * st.playbackRate;
    if (st.nowBars > st.chart.lastNoteTime() + 1) {
      st.playing = false;
    }
  }
  field_.update(st.chart, st.nowBars, dt, st.settings);
  for (const auto &event : judgments_.advance(st.nowBars)) {
    if (event.result != Judgment::Miss && event.type != NoteType::Sub) {
      st.audio.hitSound().play();
    }
  }
  if (!st.playing) {
    judgments_.advance(st.chart.lastNoteTime() + st.windows.miss + 1);
  }
  if (st.tutorial) {
    // Keep the music's outro after the final exercise, without an ending
    // animation or result screen.
    return !st.playing;
  }
  const auto &score = judgments_.score();
  if (judgments_.failed()) {
    beginEnding(st, EndingKind::Failed);
    return false;
  }
  if (score.total > 0 &&
      score.perfect + score.good + score.miss == score.total) {
    beginEnding(st, score.miss > 0   ? EndingKind::Cleared
                    : score.good > 0 ? EndingKind::FullCombo
                                     : EndingKind::AllPerfect);
    return false;
  }
  if (!st.playing) {
    beginEnding(st, EndingKind::Cleared);
    return false;
  }
  return false;
}
GameplayAction GameplayStage::draw(AppState &st) {
  auto &r = st.render;
  if (!st.chartLoaded) {
    return GameplayAction::None;
  }

  field_.draw(r, st.layout, st.chart, st.nowBars,
              judgments_.score().worstJudgment(), st.settings.apFcIndicator);

  const auto barTime = st.chart.barDurationSeconds();
  for (const auto layer : {NoteLayer::Hold, NoteLayer::Regular}) {
    notes_.draw(r, st.chart.notes, NoteSide::Center, st.layout, st.nowBars,
                st.windows.perfect, st.settings, st.chart.barPerMin,
                judgments_.track(NoteSide::Center), layer, st.playbackRate);
    if (st.chart.leftRegion != RegionType::None) {
      notes_.draw(r, st.chart.notesLeft, NoteSide::Left, st.layout, st.nowBars,
                  st.windows.perfect, st.settings, st.chart.barPerMin,
                  judgments_.track(NoteSide::Left), layer, st.playbackRate);
    }
    if (st.chart.rightRegion != RegionType::None) {
      notes_.draw(r, st.chart.notesRight, NoteSide::Right, st.layout,
                  st.nowBars, st.windows.perfect, st.settings,
                  st.chart.barPerMin, judgments_.track(NoteSide::Right), layer,
                  st.playbackRate);
    }
  }
  for (const auto layer : {HitEffectLayer::Flash, HitEffectLayer::Particles}) {
    if (layer == HitEffectLayer::Particles) {
      field_.drawSliders(r, st.layout, st.chart, SliderLayer::Glow);
    }
    effects_.draw(r, st.chart.notes, NoteSide::Center, RegionType::None,
                  st.layout, st.nowBars, barTime, st.playbackRate,
                  judgments_.track(NoteSide::Center), layer,
                  st.settings.particleDetail);
    if (st.chart.leftRegion != RegionType::None) {
      effects_.draw(r, st.chart.notesLeft, NoteSide::Left, st.chart.leftRegion,
                    st.layout, st.nowBars, barTime, st.playbackRate,
                    judgments_.track(NoteSide::Left), layer,
                    st.settings.particleDetail);
    }
    if (st.chart.rightRegion != RegionType::None) {
      effects_.draw(r, st.chart.notesRight, NoteSide::Right,
                    st.chart.rightRegion, st.layout, st.nowBars, barTime,
                    st.playbackRate, judgments_.track(NoteSide::Right), layer,
                    st.settings.particleDetail);
    }
  }

  field_.drawSliders(r, st.layout, st.chart, SliderLayer::Body);
  if (ending_.active()) {
    ending_.draw(r);
    if (!ending_.failed()) {
      hud_.draw(st, judgments_.score(), judgments_.health(), judgments_.combo(),
                false);
    }
    return GameplayAction::None;
  }
  return hud_.draw(st, judgments_.score(), judgments_.health(),
                   judgments_.combo());
}
} // namespace dnx
