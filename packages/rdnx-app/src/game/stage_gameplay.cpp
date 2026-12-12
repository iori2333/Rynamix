#include "dnx/stage_gameplay.h"
#include "dnx/app_state.h"
#include "dnx/hit_sound.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <utility>

namespace dnx {
namespace {

std::array<bool, 2> automaticMixers(const AppState &state) {
  switch (state.effectiveAutoplayOptions().mode) {
  case AutoMode::Off:
    return {false, false};
  case AutoMode::LeftAuto:
    return {true, false};
  case AutoMode::RightAuto:
    return {false, true};
  case AutoMode::LeftRightAuto:
  case AutoMode::FullAuto:
    return {true, true};
  }
  std::unreachable();
}

} // namespace

void GameplayStage::loadHud(AppState &st, const GameplayTheme &theme) {
  if (loadedTheme_ == theme.id) {
    return;
  }
  if (!loadedTheme_) {
    field_.loadAnimations();
  }
  ending_.load(st.render, theme);
  notes_ = {};
  field_.load(st.render, theme);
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
  judgments_.reset(st.chart, st.windows, st.effectiveAutoplayOptions(), bleed,
                   character ? character->health : HealthModifiers{});
  chordHighlights_ = st.settings.chordHighlight && !st.tutorial
                         ? chordHighlights(st.chart)
                         : ChordHighlights{};
  notes_.load(st.render, theme,
              !chordHighlights_[0].empty() || !chordHighlights_[1].empty() ||
                  !chordHighlights_[2].empty());
  if (st.settings.showMeasureGuides) {
    notes_.prepareMeasureGuides(st.chart);
  }
  lastNoteBars_ = st.chart.lastNoteTime();
  restart(st);
  if (st.rankHealth) {
    judgments_.carryHealth(*st.rankHealth);
  }
  const auto tr = st.settings.texts();
  const auto title =
      st.tutorial ? tr.format(TextId::TutorialWindowTitle, tr(TextId::Tutorial))
                  : tr.format(TextId::GameplayWindowTitle, st.chart.songName,
                              difficultyDisplayName(st.chart.difficulty, tr),
                              st.chart.level);
  SDL_SetWindowTitle(SDL_GetRenderWindow(st.render.handle()), title.c_str());
}
void GameplayStage::restart(AppState &st) {
  ending_.reset();
  hud_.reset();
  audioFadeStarted_ = false;
  manualJudgment_.reset();
  st.audio.stop();
  seek(st, st.chart.timeOffset);
  if (!st.tutorial && !st.replay && !st.replayChart.songKey.empty() &&
      st.effectiveAutoplayOptions().mode == AutoMode::Off) {
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    recording_.emplace();
    recording_->data.chart = st.replayChart;
    recording_->data.chartSignature = replayChartSignature(st.chart);
    recording_->summary.playedAt = now / static_cast<SDL_Time>(SDL_NS_PER_MS);
    recording_->summary.judgeMode = st.gameOptions().judgeMode;
  }
}
void GameplayStage::seek(AppState &st, double bars) {
  ending_.releaseVideo();
  recording_.reset();
  replayFrame_ = 0;
  st.nowBars = bars;
  if (st.audio.isLoaded()) {
    st.audio.seek(audioSeconds(bars, st.chart));
  }
  manualJudgment_.reset();
  judgments_.seek(bars);
  field_.seek(st.chart, bars, st.settings, automaticMixers(st));
}
void GameplayStage::beginEnding(AppState &st, EndingKind kind) {
  st.playing = false;
  ending_.begin(kind);
  ending_.preload(st.render, kind);
  if (recording_) {
    if (kind == EndingKind::Failed || judgments_.score().total == 0 ||
        recording_->data.frames.empty()) {
      recording_.reset();
    } else {
      const auto &score = judgments_.score();
      recording_->summary.result = {score.value(), score.perfect, score.good,
                                    score.miss, score.grade()};
    }
  }
  if (kind == EndingKind::Failed) {
    if (st.audio.isPlaying() && !audioFadeStarted_) {
      st.audio.fadeOut(1.8);
      audioFadeStarted_ = true;
    }
    st.audio.playFailureSound();
  }
}
std::optional<Replay> GameplayStage::takeReplay() {
  if (!ending_.active()) {
    return std::nullopt;
  }
  return std::exchange(recording_, std::nullopt);
}

void GameplayStage::judgeFrame(AppState &st, const PointerInput &input,
                               bool interactive, double dt, Uint64 frameTime) {
  if (interactive && st.playing && !ending_.active()) {
    manualJudgment_.process(st, judgments_, field_, input, dt, frameTime);
  }
  for (const auto &event : judgments_.advance(st.nowBars)) {
    if (event.result != Judgment::Miss && event.type != NoteType::Sub) {
      st.audio.hitSound().play(event.type);
    }
  }
  if (!st.playing) {
    judgments_.advance(lastNoteBars_ + st.windows.miss + 1);
  }
}

bool GameplayStage::update(AppState &st, const PointerInput &input,
                           bool interactive, double dt) {
  hud_.update(!st.playing && !ending_.active(), dt);
  if (ending_.active()) {
    if (ending_.failed() && st.audio.isLoaded() && st.audio.isPlaying()) {
      st.nowBars = chartBars(st.audio.position(), st.chart);
    } else {
      st.nowBars += dt * st.chart.barPerMin / 60 * st.gameRate();
    }
    field_.update(st.chart, st.nowBars, dt, st.settings, automaticMixers(st));
    if (!ending_.failed() && st.audio.isPlaying() && !audioFadeStarted_) {
      const double remaining =
          (st.audio.duration() - st.audio.position()) / st.gameRate();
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
  const auto frameTime = SDL_GetTicksNS();
  if (st.audio.isLoaded()) {
    st.playing = st.audio.isPlaying();
    st.nowBars = chartBars(
        st.playing ? st.audio.position() : st.audio.duration(), st.chart);
    const double remaining =
        (st.audio.duration() - st.audio.position()) / st.gameRate();
    if (st.playing && remaining <= .7 && !audioFadeStarted_) {
      st.audio.fadeOut(remaining);
      audioFadeStarted_ = true;
    }
  } else {
    st.nowBars += dt * st.chart.barPerMin / 60.0 * st.gameRate();
    if (st.nowBars > lastNoteBars_ + 1) {
      st.playing = false;
    }
  }
  if (st.replay) {
    const double nowBars = st.nowBars;
    const bool playing = st.playing;
    const auto &frames = st.replay->frames;
    // Only differences within a frame matter. Use the same origin even if the
    // current app session is younger than a recorded input's delivery delay.
    constexpr Uint64 replayClock = std::numeric_limits<Uint64>::max();
    while (replayFrame_ < frames.size() &&
           (!playing || frames[replayFrame_].bars <= nowBars)) {
      const auto &frame = frames[replayFrame_++];
      st.nowBars = frame.bars;
      st.playing = frame.playing;
      replayInput_.restoreFrame(frame.events, frame.active, replayClock);
      judgeFrame(st, replayInput_, frame.interactive, frame.dt, replayClock);
    }
    st.nowBars = nowBars;
    st.playing = playing && replayFrame_ < frames.size();
  } else {
    if (recording_ && recording_->data.frames.size() == maxReplayFrames) {
      recording_.reset();
    }
    if (recording_) {
      ReplayFrame frame{st.nowBars, dt, interactive, st.playing, {}, {}};
      frame.events.assign(input.events().begin(), input.events().end());
      frame.active.assign(input.active().begin(), input.active().end());
      for (auto &event : frame.events) {
        event.timestamp = event.timestamp && event.timestamp < frameTime
                              ? frameTime - event.timestamp
                              : 0;
      }
      recording_->data.frames.push_back(std::move(frame));
    }
    judgeFrame(st, input, interactive, dt, frameTime);
  }
  field_.update(st.chart, st.nowBars, dt, st.settings, automaticMixers(st));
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
  constexpr double videoLeadSeconds = .8;
  const double barsPerSecond = st.chart.barPerMin / 60.0 * st.gameRate();
  if (score.total > 0 && score.miss == 0 &&
      lastNoteBars_ - st.nowBars <= videoLeadSeconds * barsPerSecond) {
    ending_.preload(st.render, score.good > 0 ? EndingKind::FullCombo
                                              : EndingKind::AllPerfect);
  } else {
    ending_.releaseVideo();
  }
  return false;
}
GameplayAction GameplayStage::draw(AppState &st, double leadInRemaining) {
  auto &r = st.render;
  if (!st.chartLoaded) {
    return GameplayAction::None;
  }

  const bool preparing = leadInRemaining > 0;
  const float dropSpeed =
      normalizedDropSpeed(st.settings.scrollSpeed, st.chart.barPerMin);
  double visualBars = st.nowBars;
  if (preparing) {
    const double rate = st.chart.barPerMin / 60.0 * st.gameRate();
    const double travel = .5 / dropSpeed;
    const double extra = std::max(0.0, travel - rate * leadInDuration);
    const double fraction = leadInRemaining / leadInDuration;
    visualBars = st.chart.timeOffset - rate * leadInRemaining -
                 extra * fraction * fraction;
  }

  field_.draw(r, st.layout, st.chart, visualBars,
              judgments_.score().worstJudgment(), st.settings.apFcIndicator);

  const auto barTime = st.chart.barDurationSeconds();
  const bool accel = !st.tutorial && st.gameOptions().accel;
  if (!preparing && st.settings.showMeasureGuides) {
    notes_.drawMeasureGuides(r, st.layout, st.chart, st.nowBars, dropSpeed,
                             accel, lastNoteBars_);
  }
  const auto drawNotes = [&](NoteSide side, NoteLayer layer) {
    notes_.draw(r, notesFor(st.chart, side), side, st.layout, visualBars,
                st.windows.perfect, dropSpeed, st.chart.barPerMin,
                judgments_.track(side), layer, st.gameRate(), accel,
                st.settings.chainCenterPattern,
                chordHighlights_[static_cast<std::size_t>(side)]);
  };
  for (const auto layer : {NoteLayer::Hold, NoteLayer::Regular}) {
    drawNotes(NoteSide::Center, layer);
    if (st.chart.leftRegion != RegionType::None) {
      drawNotes(NoteSide::Left, layer);
    }
    if (st.chart.rightRegion != RegionType::None) {
      drawNotes(NoteSide::Right, layer);
    }
  }
  for (const auto layer : {HitEffectLayer::Flash, HitEffectLayer::Particles}) {
    if (layer == HitEffectLayer::Particles) {
      field_.drawSliders(r, st.layout, st.chart, SliderLayer::Glow);
    }
    if (preparing) {
      continue;
    }
    effects_.draw(r, st.chart.notes, NoteSide::Center, RegionType::None,
                  st.layout, st.nowBars, barTime, st.gameRate(),
                  judgments_.track(NoteSide::Center), layer,
                  st.settings.particleDetail);
    if (st.chart.leftRegion != RegionType::None) {
      effects_.draw(r, st.chart.notesLeft, NoteSide::Left, st.chart.leftRegion,
                    st.layout, st.nowBars, barTime, st.gameRate(),
                    judgments_.track(NoteSide::Left), layer,
                    st.settings.particleDetail);
    }
    if (st.chart.rightRegion != RegionType::None) {
      effects_.draw(r, st.chart.notesRight, NoteSide::Right,
                    st.chart.rightRegion, st.layout, st.nowBars, barTime,
                    st.gameRate(), judgments_.track(NoteSide::Right), layer,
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
                   judgments_.combo(), !preparing);
}
} // namespace dnx
