#include "dnx/stage_gameplay.h"
#include "dnx/app_state.h"
#include "dnx/hit_sound.h"
#include "dnx/resources.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <ranges>
#include <span>

namespace dnx {
namespace {

struct WorldPoint {
  float x;
  float y;
};

struct WorldTouch {
  PointerInput::Id id;
  WorldPoint point;
  bool began;
};

struct HitGuard {
  int slowCount = 0;
  int fastCount = 0;
  double fastTime = -1.0;

  bool allows(double noteTime) const {
    return (fastCount == 0 && slowCount < 1) || fastTime == noteTime;
  }
  void addFast(double noteTime) {
    ++fastCount;
    fastTime = noteTime;
  }
};

struct InputDecision {
  Judgment grade;
  bool useGuard = false;
  bool slowBefore = false;
  bool fastBefore = false;
  bool slowAfter = false;
  bool fastAfter = false;
};

WorldPoint worldPoint(const Renderer &renderer, float x, float y) {
  const float designX = x * 1920.f / static_cast<float>(renderer.logicalW());
  const float designY = y * 1080.f / static_cast<float>(renderer.logicalH());
  return {designX - 960.f, 540.f - designY};
}

std::span<const Note> notesFor(const Chart &chart, NoteSide side) {
  switch (side) {
  case NoteSide::Center:
    return chart.notes;
  case NoteSide::Left:
    return chart.notesLeft;
  case NoteSide::Right:
    return chart.notesRight;
  }
  std::unreachable();
}

std::vector<WorldTouch> frameTouches(const Renderer &renderer,
                                     const PointerInput &input) {
  std::vector<WorldTouch> touches;
  touches.reserve(input.active().size() + input.events().size());
  for (const auto &pointer : input.active()) {
    const bool began = std::ranges::any_of(input.events(), [&](const auto &e) {
      return e.id == pointer.id && e.phase == PointerInput::Phase::Down;
    });
    touches.push_back(
        {pointer.id, worldPoint(renderer, pointer.x, pointer.y), began});
  }
  for (const auto &event : input.events()) {
    if (event.phase == PointerInput::Phase::Up) {
      touches.push_back(
          {event.id, worldPoint(renderer, event.x, event.y), false});
    }
  }
  return touches;
}

std::optional<InputDecision> tapDecision(double d, const JudgeWindows &w) {
  if (d >= 0) {
    if (d <= w.perfect) {
      return InputDecision{Judgment::Perfect, true, false, true};
    }
    if (d <= w.good) {
      return InputDecision{Judgment::Good, true, false, true};
    }
    return InputDecision{Judgment::Miss};
  }
  if (d >= -w.perfect) {
    return InputDecision{Judgment::Perfect, false, true};
  }
  if (d >= -w.good) {
    return InputDecision{Judgment::Good, false, true};
  }
  return InputDecision{Judgment::Miss};
}

std::optional<InputDecision> holdDecision(double d, const JudgeWindows &w) {
  if (d >= 0) {
    if (d <= w.perfect) {
      return InputDecision{Judgment::Perfect, true, false, false, true};
    }
    if (d <= w.good) {
      return InputDecision{Judgment::Good, true, false, false, true};
    }
    return InputDecision{Judgment::Miss};
  }
  if (d >= -w.perfect) {
    return InputDecision{Judgment::Perfect, false, false, false, true};
  }
  if (d >= -w.good) {
    return InputDecision{Judgment::Good, false, false, false, true};
  }
  return InputDecision{Judgment::Miss};
}

std::optional<InputDecision> pianoChainDecision(double d, const JudgeWindows &w,
                                                bool began) {
  if (d < 0) {
    if (d >= -w.perfect) {
      if (!began) {
        return std::nullopt;
      }
      return InputDecision{Judgment::Perfect, false, true};
    }
    if (d >= -w.good) {
      return InputDecision{Judgment::Good, false, began};
    }
    return InputDecision{Judgment::Miss, false, began};
  }
  if (d <= w.perfect) {
    if (began) {
      return InputDecision{Judgment::Perfect, true, false, true};
    }
    if (d <= w.perfect * .5f) {
      return InputDecision{Judgment::Perfect};
    }
  }
  return std::nullopt;
}

std::optional<InputDecision> mixerDecision(double d, const JudgeWindows &w) {
  if (d < 0) {
    if (d >= -w.perfect) {
      return InputDecision{Judgment::Perfect};
    }
    if (d >= -w.good) {
      return InputDecision{Judgment::Good};
    }
    return InputDecision{Judgment::Miss};
  }
  if (d <= w.perfect) {
    return InputDecision{Judgment::Perfect};
  }
  return std::nullopt;
}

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
  judgments_.reset(st.chart, st.windows, st.effectiveAutoplayOptions(),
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
  holds_.clear();
  mixerPointers_.fill(std::nullopt);
  st.audio.stop();
  seek(st, st.chart.timeOffset);
}
void GameplayStage::seek(AppState &st, double bars) {
  st.nowBars = bars;
  if (st.audio.isLoaded()) {
    st.audio.seek(audioSeconds(bars, st.chart));
  }
  holds_.clear();
  mixerPointers_.fill(std::nullopt);
  judgments_.seek(bars);
  field_.seek(st.chart, bars, st.settings, automaticMixers(st));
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
void GameplayStage::processInput(AppState &st, const PointerInput &input,
                                 double dt) {
  if (!st.playing || ending_.active()) {
    return;
  }

  const auto touches = frameTouches(st.render, input);
  HitGuard guard;
  auto applyDecision = [&](NoteSide side, std::size_t index, const Note &note,
                           const InputDecision &decision) {
    if (decision.slowBefore) {
      ++guard.slowCount;
    }
    if (decision.useGuard && !guard.allows(note.time)) {
      return;
    }
    if (decision.fastBefore) {
      guard.addFast(note.time);
    }
    const auto sideIndex = static_cast<std::size_t>(side);
    const auto event =
        judgments_.judge(sideIndex, index, st.nowBars, decision.grade);
    if (!event) {
      return;
    }
    if (decision.slowAfter) {
      ++guard.slowCount;
    }
    if (decision.fastAfter) {
      guard.addFast(note.time);
    }
    if (event->result != Judgment::Miss) {
      st.audio.hitSound().play();
    }
    if (event->type != NoteType::Hold || event->result == Judgment::Miss) {
      return;
    }
    const auto notes = notesFor(st.chart, side);
    const auto tail = findNoteById(notes, note.subId);
    if (tail != notes.end()) {
      holds_.push_back(
          {side, index, static_cast<std::size_t>(tail - notes.begin()), 0});
    }
  };

  auto processPiano = [&] {
    if (!judgments_.manual(NoteSide::Center)) {
      return;
    }
    const std::span<const Note> notes = st.chart.notes;
    for (const auto &touch : touches) {
      if (!pianoHitRegion(touch.point.x, touch.point.y)) {
        continue;
      }
      const float rectX =
          pianoTouchRectX(touch.point.x, 0.f, st.layout.pianoWidth());
      for (std::size_t index = 0; index < notes.size(); ++index) {
        const auto &note = notes[index];
        if (note.type != NoteType::Tap && note.type != NoteType::Chain &&
            note.type != NoteType::Hold) {
          continue;
        }
        if (judgments_.track(NoteSide::Center)[index].result) {
          continue;
        }
        const double d = note.time - st.nowBars;
        if (d > st.windows.miss) {
          break;
        }
        if (d < -st.windows.miss) {
          continue;
        }
        if (!touchRectOverlapsNote(note, rectX, .6f)) {
          continue;
        }
        std::optional<InputDecision> decision;
        if (note.type == NoteType::Tap && touch.began) {
          decision = tapDecision(d, st.windows);
        } else if (note.type == NoteType::Chain) {
          decision = pianoChainDecision(d, st.windows, touch.began);
        } else if (note.type == NoteType::Hold && touch.began) {
          decision = holdDecision(d, st.windows);
        }
        if (decision) {
          applyDecision(NoteSide::Center, index, note, *decision);
        }
      }
    }
  };

  auto updateMixerSlider = [&](NoteSide side) {
    const bool left = side == NoteSide::Left;
    const auto slot = left ? 0 : 1;
    const WorldTouch *inside = nullptr;
    for (const auto &touch : touches) {
      if (sideHitRegion(RegionType::Mixer, side, touch.point.x,
                        touch.point.y)) {
        inside = &touch;
      }
    }
    if (inside) {
      field_.setSliderY(left, inside->point.y);
      mixerPointers_[slot] = inside->id;
      return;
    }
    const auto held =
        std::ranges::find_if(touches, [&](const WorldTouch &touch) {
          return mixerPointers_[slot] && touch.id == *mixerPointers_[slot];
        });
    if (held != touches.end()) {
      field_.setSliderY(left, held->point.y);
    } else {
      mixerPointers_[slot].reset();
    }
  };

  auto processMixer = [&](NoteSide side) {
    if (!judgments_.manual(side)) {
      return;
    }
    updateMixerSlider(side);
    const bool left = side == NoteSide::Left;
    const auto notes = notesFor(st.chart, side);
    const float rectX = mixerTouchRectX(field_.sliderY(left));
    for (std::size_t index = 0; index < notes.size(); ++index) {
      const auto &note = notes[index];
      if (note.type != NoteType::Chain) {
        continue;
      }
      if (judgments_.track(side)[index].result) {
        continue;
      }
      const double d = note.time - st.nowBars;
      if (d > st.windows.miss) {
        break;
      }
      if (d < -st.windows.miss) {
        continue;
      }
      if (!touchRectOverlapsNote(note, rectX, 1.5277778f)) {
        continue;
      }
      if (const auto decision = mixerDecision(d, st.windows)) {
        applyDecision(side, index, note, *decision);
      }
    }
  };

  auto processPad = [&](NoteSide side) {
    if (!judgments_.manual(side)) {
      return;
    }
    const auto notes = notesFor(st.chart, side);
    for (const auto &touch : touches) {
      if (!sideHitRegion(RegionType::Pad, side, touch.point.x, touch.point.y)) {
        continue;
      }
      const float rectX = sideTouchRectX(touch.point.y, 0.f);
      for (std::size_t index = 0; index < notes.size(); ++index) {
        const auto &note = notes[index];
        if (note.type != NoteType::Tap && note.type != NoteType::Hold) {
          continue;
        }
        if (judgments_.track(side)[index].result) {
          continue;
        }
        const double d = note.time - st.nowBars;
        if (d > st.windows.miss) {
          break;
        }
        if (d < -st.windows.miss) {
          continue;
        }
        if (!touch.began || !touchRectOverlapsNote(note, rectX, .6f)) {
          continue;
        }
        if (note.type == NoteType::Tap) {
          if (const auto decision = tapDecision(d, st.windows)) {
            applyDecision(side, index, note, *decision);
          }
        } else if (note.type == NoteType::Hold) {
          if (const auto decision = holdDecision(d, st.windows)) {
            applyDecision(side, index, note, *decision);
          }
        }
      }
    }
  };

  processPiano();
  if (st.chart.leftRegion == RegionType::Mixer) {
    processMixer(NoteSide::Left);
  } else if (st.chart.leftRegion == RegionType::Pad) {
    processPad(NoteSide::Left);
  }
  if (st.chart.rightRegion == RegionType::Mixer) {
    processMixer(NoteSide::Right);
  } else if (st.chart.rightRegion == RegionType::Pad) {
    processPad(NoteSide::Right);
  }

  for (auto hold = holds_.begin(); hold != holds_.end();) {
    const auto notes = notesFor(st.chart, hold->side);
    const auto &tail = notes[hold->tailIndex];
    if (tail.type != NoteType::Sub ||
        judgments_.track(hold->side)[hold->tailIndex].result) {
      hold = holds_.erase(hold);
      continue;
    }
    if (st.nowBars >= tail.time - st.windows.perfect) {
      const auto event =
          judgments_.judge(static_cast<std::size_t>(hold->side),
                           hold->tailIndex, st.nowBars, Judgment::Perfect);
      if (event && event->result != Judgment::Miss) {
        st.audio.hitSound().play();
      }
      hold = holds_.erase(hold);
      continue;
    }

    const auto &head = notes[hold->headIndex];
    const bool overlap = std::ranges::any_of(touches, [&](const auto &touch) {
      if (hold->side == NoteSide::Center) {
        return pianoHitRegion(touch.point.x, touch.point.y) &&
               touchRectOverlapsNote(
                   head,
                   pianoTouchRectX(touch.point.x, 0.f, st.layout.pianoWidth()),
                   .6f);
      }
      return sideHitRegion(RegionType::Pad, hold->side, touch.point.x,
                           touch.point.y) &&
             touchRectOverlapsNote(head, sideTouchRectX(touch.point.y, 0.f),
                                   .6f);
    });
    if (overlap) {
      hold->unheldFrames = 0;
      ++hold;
      continue;
    }
    if (hold->unheldFrames < 2) {
      ++hold->unheldFrames;
      ++hold;
      continue;
    }
    const double delta = std::abs(tail.time - st.nowBars);
    if (delta >= st.windows.good) {
      const double fifthOfSecond = dt > 0 ? 1.0 / dt / 5.0 : 0.0;
      if (fifthOfSecond >= static_cast<double>(hold->unheldFrames)) {
        ++hold->unheldFrames;
        ++hold;
        continue;
      }
      if (delta <= st.windows.good) {
        ++hold->unheldFrames;
        ++hold;
        continue;
      }
    }
    const Judgment grade = delta < st.windows.perfect ? Judgment::Perfect
                           : delta < st.windows.good  ? Judgment::Good
                                                      : Judgment::Miss;
    const auto event = judgments_.judge(static_cast<std::size_t>(hold->side),
                                        hold->tailIndex, st.nowBars, grade);
    if (event && event->result != Judgment::Miss) {
      st.audio.hitSound().play();
    }
    hold = holds_.erase(hold);
  }
}

bool GameplayStage::update(AppState &st, const PointerInput &input,
                           bool interactive, double dt) {
  hud_.update(!st.playing && !ending_.active(), dt);
  if (ending_.active()) {
    if (ending_.failed() && st.audio.isLoaded() && st.audio.isPlaying()) {
      st.nowBars = chartBars(st.audio.position(), st.chart);
    } else {
      st.nowBars += dt * st.chart.barPerMin / 60 * st.playbackRate;
    }
    field_.update(st.chart, st.nowBars, dt, st.settings, automaticMixers(st));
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
  if (interactive) {
    processInput(st, input, dt);
  }
  field_.update(st.chart, st.nowBars, dt, st.settings, automaticMixers(st));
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
