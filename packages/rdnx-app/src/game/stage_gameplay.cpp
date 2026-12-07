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

struct WorldPoint {
  float x;
  float y;
};

struct WorldTouch {
  PointerInput::Id id;
  WorldPoint point;
  bool began;
  Uint64 timestamp;
};

struct HitGuard {
  int slowCount = 0;
  int fastCount = 0;
  double fastTime = -1.0;

  bool allows(double noteTime) const {
    return (fastCount == 0 && slowCount < 1) || fastTime == noteTime;
  }
  void addFast(double noteTime, bool rememberTime) {
    ++fastCount;
    if (rememberTime) {
      fastTime = noteTime;
    }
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
                                     const PointerInput &input,
                                     Uint64 frameTime) {
  std::vector<WorldTouch> touches;
  touches.reserve(input.active().size() + input.events().size());
  const auto inside = [&](float x, float y) {
    return x >= 0 && x < renderer.logicalW() && y >= 0 &&
           y < renderer.logicalH();
  };
  for (const auto &event : input.events()) {
    if ((event.phase == PointerInput::Phase::Down ||
         event.phase == PointerInput::Phase::Move) &&
        inside(event.x, event.y)) {
      touches.push_back(
          {event.id, worldPoint(renderer, event.x, event.y),
           event.phase == PointerInput::Phase::Down,
           event.timestamp ? std::min(event.timestamp, frameTime) : frameTime});
    }
  }
  for (const auto &pointer : input.active()) {
    if (inside(pointer.x, pointer.y)) {
      touches.push_back({pointer.id, worldPoint(renderer, pointer.x, pointer.y),
                         false, frameTime});
    }
  }
  std::ranges::stable_sort(touches, {}, &WorldTouch::timestamp);
  return touches;
}

std::optional<InputDecision> tapDecision(double d, const JudgeWindows &w) {
  if (d >= 0) {
    if (d <= w.perfect) {
      return InputDecision{.grade = Judgment::Perfect,
                           .useGuard = true,
                           .fastBefore = true};
    }
    if (d <= w.good) {
      return InputDecision{.grade = Judgment::Good,
                           .useGuard = true,
                           .fastBefore = true};
    }
    return InputDecision{.grade = Judgment::Miss,
                         .useGuard = true,
                         .fastBefore = true};
  }
  if (d >= -w.perfect) {
    return InputDecision{.grade = Judgment::Perfect, .slowBefore = true};
  }
  if (d >= -w.good) {
    return InputDecision{.grade = Judgment::Good, .slowBefore = true};
  }
  return InputDecision{.grade = Judgment::Miss, .slowBefore = true};
}

std::optional<InputDecision> holdDecision(double d, const JudgeWindows &w) {
  if (d >= 0) {
    if (d <= w.perfect) {
      return InputDecision{.grade = Judgment::Perfect,
                           .useGuard = true,
                           .fastAfter = true};
    }
    if (d <= w.good) {
      return InputDecision{.grade = Judgment::Good,
                           .useGuard = true,
                           .fastAfter = true};
    }
    return InputDecision{.grade = Judgment::Miss,
                         .useGuard = true,
                         .fastAfter = true};
  }
  if (d >= -w.perfect) {
    return InputDecision{.grade = Judgment::Perfect, .slowAfter = true};
  }
  if (d >= -w.good) {
    return InputDecision{.grade = Judgment::Good, .slowAfter = true};
  }
  return InputDecision{.grade = Judgment::Miss, .slowAfter = true};
}

std::optional<InputDecision> pianoChainDecision(double d, const JudgeWindows &w,
                                                bool began) {
  if (d < 0) {
    if (d >= -w.perfect) {
      if (!began) {
        return std::nullopt;
      }
      return InputDecision{.grade = Judgment::Perfect, .slowBefore = true};
    }
    if (d >= -w.good) {
      return InputDecision{.grade = Judgment::Good, .slowBefore = began};
    }
    return InputDecision{.grade = Judgment::Miss, .slowBefore = began};
  }
  if (d <= w.perfect) {
    if (began) {
      return InputDecision{.grade = Judgment::Perfect,
                           .useGuard = true,
                           .fastBefore = true};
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
  effects_.load(st.render);
  hud_.load(st.render);
  ending_.load(st.render);
  hudLoaded_ = true;
}
void GameplayStage::enter(AppState &st) {
  loadHud(st);
  field_.load(st.render);
  const auto &options = st.gameOptions();
  const bool bleed = !st.tutorial && options.bleed;
  const auto slot = slotIndex(DecorationSlot::Character);
  const auto *character =
      bleed && options.characterHealth
          ? selectedDecoration(st.library.decorations[slot],
                               st.settings.decorations.paths[slot])
          : nullptr;
  judgments_.reset(st.chart, st.windows, st.effectiveAutoplayOptions(),
                   bleed, character ? character->health : HealthModifiers{});
  chordHighlights_ = st.settings.chordHighlight && !st.tutorial
                         ? chordHighlights(st.chart)
                         : ChordHighlights{};
  notes_.load(st.render, !chordHighlights_[0].empty() ||
                             !chordHighlights_[1].empty() ||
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
  holds_.clear();
  mixerPointers_.fill(std::nullopt);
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
  holds_.clear();
  mixerPointers_.fill(std::nullopt);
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
void GameplayStage::processInput(AppState &st, const PointerInput &input,
                                 double dt, Uint64 frameTime) {
  if (!st.playing || ending_.active()) {
    return;
  }

  const auto touches = frameTouches(st.render, input, frameTime);
  const double barsPerSecond = st.chart.barPerMin / 60.0 * st.gameRate();
  const auto &options = st.gameOptions();
  HitGuard guard;
  double sampleBars = st.nowBars;
  auto applyDecision = [&](NoteSide side, std::size_t index, const Note &note,
                           const InputDecision &decision,
                           bool checkGuard = true) {
    if (decision.slowBefore) {
      ++guard.slowCount;
    }
    if (checkGuard && decision.useGuard && !guard.allows(note.time)) {
      return;
    }
    if (decision.fastBefore) {
      guard.addFast(note.time, decision.grade != Judgment::Miss);
    }
    const auto event = judgments_.judge(side, index, sampleBars, decision.grade);
    if (!event) {
      return;
    }
    if (decision.slowAfter) {
      ++guard.slowCount;
    }
    if (decision.fastAfter) {
      guard.addFast(note.time, true);
    }
    if (event->result != Judgment::Miss) {
      st.audio.hitSound().play(event->type);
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

  constexpr float touchWidth = .6f;
  auto touchRect = [&](NoteSide side,
                       const WorldTouch &touch) -> std::optional<float> {
    if (!judgments_.manual(side)) {
      return std::nullopt;
    }
    if (side == NoteSide::Center) {
      if (pianoHitRegion(touch.point.x, touch.point.y)) {
        return pianoTouchRectX(touch.point.x, 0.f, st.layout.pianoWidth());
      }
    } else if (touch.began && sideHitRegion(RegionType::Pad, side, touch.point.x,
                                            touch.point.y)) {
      return sideTouchRectX(touch.point.y, 0.f);
    }
    return std::nullopt;
  };
  auto visitTouchNotes = [&](NoteSide side, float rectX, auto visit) {
    const auto notes = notesFor(st.chart, side);
    const auto track = judgments_.track(side);
    const auto first = std::ranges::lower_bound(
        notes, sampleBars - st.windows.miss, {}, &Note::time);
    for (std::size_t index = first - notes.begin(); index < notes.size();
         ++index) {
      const auto &note = notes[index];
      const double d = note.time - sampleBars;
      if (d > st.windows.miss) {
        break;
      }
      if (d < -st.windows.miss || track[index].result ||
          !touchRectOverlapsNote(note, rectX, touchWidth)) {
        continue;
      }
      visit(index, note, d);
    }
  };
  auto touchDecision = [&](NoteSide side, NoteType type, double d,
                           bool began) -> std::optional<InputDecision> {
    if (type == NoteType::Tap && began) {
      return tapDecision(d, st.windows);
    }
    if (type == NoteType::Hold && began) {
      return holdDecision(d, st.windows);
    }
    if (type == NoteType::Chain && side == NoteSide::Center) {
      return pianoChainDecision(d, st.windows, began);
    }
    return std::nullopt;
  };
  auto closestTouchNote = [&](NoteSide side, float rectX,
                              bool tapsOnly = false) {
    const Note *closest = nullptr;
    std::pair<double, float> distance;
    visitTouchNotes(side, rectX, [&](std::size_t, const Note &note, double d) {
      const bool eligible = tapsOnly ? note.type == NoteType::Tap
                                     : touchDecision(side, note.type, d, true)
                                           .has_value();
      if (!eligible) {
        return;
      }
      const float position = rectX + touchWidth / 2;
      const float center = note.position + note.width / 2;
      const auto candidate = std::pair{
          std::abs(d),
          std::abs(position - center) / (note.width + touchWidth)};
      if (!closest || candidate < distance) {
        closest = &note;
        distance = candidate;
      }
    });
    return std::pair{closest, distance};
  };
  auto judgeTouch = [&](NoteSide side, float rectX, bool began,
                        std::optional<float> overlapTime = std::nullopt) {
    auto tapTime = overlapTime;
    if (began && !tapTime && options.preferClosestTapInLane) {
      if (const auto *tap = closestTouchNote(side, rectX, /*tapsOnly=*/true).first) {
        tapTime = tap->time;
      }
    }
    visitTouchNotes(side, rectX, [&](std::size_t index, const Note &note,
                                     double d) {
      const auto targetTime = note.type == NoteType::Tap ? tapTime : overlapTime;
      if (targetTime && note.time != *targetTime) {
        return;
      }
      if (const auto decision = touchDecision(side, note.type, d, began)) {
        applyDecision(side, index, note, *decision, !overlapTime);
      }
    });
  };
  auto processTouchLane = [&](NoteSide side,
                              std::span<const WorldTouch> samples) {
    for (const auto &touch : samples) {
      if (const auto rect = touchRect(side, touch)) {
        judgeTouch(side, *rect, touch.began);
      }
    }
  };

  auto updateMixerSlider = [&](NoteSide side,
                               std::span<const WorldTouch> samples) {
    const bool left = side == NoteSide::Left;
    const auto slot = left ? 0 : 1;
    auto &captured = mixerPointers_[slot];
    for (const auto &sample : samples) {
      if ((captured && sample.id == *captured) ||
          sideHitRegion(RegionType::Mixer, side, sample.point.x,
                        sample.point.y)) {
        field_.setSliderY(side, sample.point.y);
        captured = sample.id;
      }
    }
  };

  auto processMixer = [&](NoteSide side, std::span<const WorldTouch> samples) {
    if (!judgments_.manual(side)) {
      return;
    }
    updateMixerSlider(side, samples);
    const auto notes = notesFor(st.chart, side);
    const float rectX = mixerTouchRectX(field_.sliderY(side));
    const auto first = std::ranges::lower_bound(
        notes, sampleBars - st.windows.miss, {}, &Note::time);
    for (std::size_t index = first - notes.begin(); index < notes.size();
         ++index) {
      const auto &note = notes[index];
      if (note.type != NoteType::Chain) {
        continue;
      }
      if (judgments_.track(side)[index].result) {
        continue;
      }
      const double d = note.time - sampleBars;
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

  auto padSide = [](const WorldTouch &touch) {
    return touch.point.x < 0 ? NoteSide::Left : NoteSide::Right;
  };
  auto padRect = [&](NoteSide side, const WorldTouch &touch) {
    const auto region =
        side == NoteSide::Left ? st.chart.leftRegion : st.chart.rightRegion;
    return region == RegionType::Pad ? touchRect(side, touch) : std::nullopt;
  };
  auto processPress = [&](const WorldTouch &touch, bool deferContested) {
    const auto side = padSide(touch);
    const auto centerRect = touchRect(NoteSide::Center, touch);
    const auto sideRect = padRect(side, touch);
    std::optional<float> closestTime;
    if (centerRect && sideRect) {
      const auto [center, centerDistance] =
          closestTouchNote(NoteSide::Center, *centerRect);
      const auto [pad, padDistance] = closestTouchNote(side, *sideRect);
      if (center && pad) {
        if (deferContested) {
          return false;
        }
        // Match the winning chart time on both lanes so exact chords survive.
        closestTime = padDistance < centerDistance ? pad->time : center->time;
      }
    }
    guard = {};
    if (centerRect) {
      judgeTouch(NoteSide::Center, *centerRect, true, closestTime);
    }
    if (sideRect) {
      judgeTouch(side, *sideRect, true, closestTime);
    }
    return true;
  };

  auto processSample = [&](std::span<const WorldTouch> samples) {
    guard = {};
    const bool resolveOverlap =
        !options.preferBottomInOverlap &&
        std::ranges::any_of(samples, [&](const WorldTouch &touch) {
          return touch.began && touchRect(NoteSide::Center, touch) &&
                 padRect(padSide(touch), touch);
        });
    if (resolveOverlap) {
      // Resolve presses with only one eligible lane before contested presses.
      const bool multiplePresses =
          std::ranges::count(samples, true, &WorldTouch::began) > 1;
      std::vector<const WorldTouch *> contested;
      for (const auto &touch : samples) {
        if (touch.began && !processPress(touch, multiplePresses)) {
          contested.push_back(&touch);
        }
      }
      for (const auto *touch : contested) {
        processPress(*touch, false);
      }
      guard = {};
      for (const auto &touch : samples) {
        // A press already evaluated the piano Chain for this pointer.
        if (touch.began || std::ranges::any_of(samples, [&](const auto &press) {
              return press.began && press.id == touch.id &&
                     press.point.x == touch.point.x &&
                     press.point.y == touch.point.y;
            })) {
          continue;
        }
        if (const auto rect = touchRect(NoteSide::Center, touch)) {
          judgeTouch(NoteSide::Center, *rect, false);
        }
      }
    } else {
      processTouchLane(NoteSide::Center, samples);
    }
    if (st.chart.leftRegion == RegionType::Mixer) {
      processMixer(NoteSide::Left, samples);
    } else if (st.chart.leftRegion == RegionType::Pad && !resolveOverlap) {
      processTouchLane(NoteSide::Left, samples);
    }
    if (st.chart.rightRegion == RegionType::Mixer) {
      processMixer(NoteSide::Right, samples);
    } else if (st.chart.rightRegion == RegionType::Pad && !resolveOverlap) {
      processTouchLane(NoteSide::Right, samples);
    }
  };
  auto samples = std::span(touches);
  while (!samples.empty() && samples.front().timestamp < frameTime) {
    const auto time = samples.front().timestamp;
    const auto end =
        std::ranges::find_if(samples, [time](const WorldTouch &sample) {
          return sample.timestamp != time;
        });
    const auto count = static_cast<std::size_t>(end - samples.begin());
    sampleBars = st.nowBars - static_cast<double>(frameTime - time) /
                                  SDL_NS_PER_SECOND * barsPerSecond;
    processSample(samples.first(count));
    samples = samples.subspan(count);
  }
  sampleBars = st.nowBars;
  processSample(samples);
  for (auto &captured : mixerPointers_) {
    if (captured &&
        std::ranges::find(input.active(), *captured,
                          &PointerInput::Pointer::id) == input.active().end()) {
      captured.reset();
    }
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
          judgments_.judge(hold->side,
                           hold->tailIndex, st.nowBars, Judgment::Perfect);
      if (event && event->result != Judgment::Miss) {
        st.audio.hitSound().play(event->type);
      }
      hold = holds_.erase(hold);
      continue;
    }

    const auto &head = notes[hold->headIndex];
    const bool overlap =
        std::ranges::any_of(input.active(), [&](const auto &pointer) {
          if (pointer.x < 0 || pointer.x >= st.render.logicalW() ||
              pointer.y < 0 || pointer.y >= st.render.logicalH()) {
            return false;
          }
          const auto point = worldPoint(st.render, pointer.x, pointer.y);
          if (hold->side == NoteSide::Center) {
            return pianoHitRegion(point.x, point.y) &&
                   touchRectOverlapsNote(
                       head,
                       pianoTouchRectX(point.x, 0.f, st.layout.pianoWidth()),
                       .6f);
          }
          return sideHitRegion(RegionType::Pad, hold->side, point.x, point.y) &&
                 touchRectOverlapsNote(head, sideTouchRectX(point.y, 0.f), .6f);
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
    const auto event = judgments_.judge(hold->side,
                                        hold->tailIndex, st.nowBars, grade);
    if (event && event->result != Judgment::Miss) {
      st.audio.hitSound().play(event->type);
    }
    hold = holds_.erase(hold);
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
  if (interactive) {
    processInput(st, input, dt, frameTime);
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
