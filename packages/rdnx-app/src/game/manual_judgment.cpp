#include "dnx/manual_judgment.h"
#include "dnx/app_state.h"
#include "dnx/field_renderer.h"
#include "dnx/hit_sound.h"
#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

namespace dnx {
namespace {

struct WorldPoint {
  float x;
  float y;
};

struct BottomPress {
  float rectX;
  std::optional<float> headTime;
};

struct WorldTouch {
  PointerInput::Id id;
  WorldPoint point;
  bool began;
  Uint64 timestamp;
  std::optional<BottomPress> bottomPress{};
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

// The remaining lane arbitration distinguishes attempts from scored notes.
enum class SampleEffect {
  None,
  EarlyAttempt,
  EarlyResult,
  LateAttempt,
  LateResult
};

struct InputDecision {
  Judgment grade;
  SampleEffect effect = SampleEffect::None;
};

WorldPoint worldPoint(const Renderer &renderer, float x, float y) {
  const float designX = x * 1920.f / static_cast<float>(renderer.logicalW());
  const float designY = y * 1080.f / static_cast<float>(renderer.logicalH());
  return {designX - 960.f, 540.f - designY};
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

Judgment windowGrade(double delta, const JudgeWindows &windows) {
  if (delta <= windows.perfect) {
    return Judgment::Perfect;
  }
  return delta <= windows.good ? Judgment::Good : Judgment::Miss;
}

InputDecision headDecision(NoteType type, double delta,
                           const JudgeWindows &windows) {
  const auto grade = windowGrade(std::abs(delta), windows);
  if (type == NoteType::Hold) {
    return {grade,
            delta >= 0 ? SampleEffect::EarlyResult : SampleEffect::LateResult};
  }
  return {grade,
          delta >= 0 ? SampleEffect::EarlyAttempt : SampleEffect::LateAttempt};
}

std::optional<InputDecision> pianoChainDecision(double d, const JudgeWindows &w,
                                                bool began) {
  if (d < 0) {
    if (d >= -w.perfect && !began) {
      return std::nullopt;
    }
    return InputDecision{windowGrade(-d, w), began ? SampleEffect::LateAttempt
                                                   : SampleEffect::None};
  }
  if (d <= w.perfect) {
    if (began) {
      return InputDecision{Judgment::Perfect, SampleEffect::EarlyAttempt};
    }
    if (d <= w.perfect * .5f) {
      return InputDecision{Judgment::Perfect};
    }
  }
  return std::nullopt;
}

std::optional<InputDecision> mixerDecision(double d, const JudgeWindows &w) {
  if (d < 0) {
    return InputDecision{windowGrade(-d, w)};
  }
  if (d <= w.perfect) {
    return InputDecision{Judgment::Perfect};
  }
  return std::nullopt;
}

} // namespace

struct ManualJudgment::Frame {
  AppState &st;
  JudgmentRun &judgments_;
  FieldRenderer &field_;
  std::vector<HoldState> &holds_;
  std::array<std::optional<PointerInput::Id>, 2> &mixerPointers_;
  double sampleBars;
  HitGuard guard{};

  void applyDecision(NoteSide side, std::size_t index, const Note &note,
                     const InputDecision &decision, bool checkGuard = true) {
    const auto effect = decision.effect;
    if (effect == SampleEffect::LateAttempt) {
      ++guard.slowCount;
    }
    const bool early = effect == SampleEffect::EarlyAttempt ||
                       effect == SampleEffect::EarlyResult;
    if (checkGuard && early && !guard.allows(note.time)) {
      return;
    }
    if (effect == SampleEffect::EarlyAttempt) {
      guard.addFast(note.time, decision.grade != Judgment::Miss);
    }
    const auto event =
        judgments_.judge(side, index, sampleBars, decision.grade);
    if (!event) {
      return;
    }
    if (effect == SampleEffect::LateResult) {
      ++guard.slowCount;
    }
    if (effect == SampleEffect::EarlyResult) {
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
  }

  static constexpr float touchWidth = .6f;
  std::optional<float> touchRect(NoteSide side, const WorldTouch &touch) {
    if (!judgments_.manual(side)) {
      return std::nullopt;
    }
    if (side == NoteSide::Center) {
      if (pianoHitRegion(touch.point.x, touch.point.y)) {
        return pianoTouchRectX(touch.point.x, 0.f, st.layout.pianoWidth());
      }
    } else if (touch.began && sideHitRegion(RegionType::Pad, side,
                                            touch.point.x, touch.point.y)) {
      return sideTouchRectX(touch.point.y, 0.f);
    }
    return std::nullopt;
  }
  void visitTouchNotes(NoteSide side, float rectX, auto visit,
                       bool includeJudged = false) {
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
      if (d < -st.windows.miss || (!includeJudged && track[index].result) ||
          !touchRectOverlapsNote(note, rectX, touchWidth)) {
        continue;
      }
      visit(index, note, d);
    }
  }
  std::optional<InputDecision> touchDecision(NoteSide side, NoteType type,
                                             double d, bool began) {
    if (began && (type == NoteType::Tap || type == NoteType::Hold)) {
      return headDecision(type, d, st.windows);
    }
    if (type == NoteType::Chain && side == NoteSide::Center) {
      return pianoChainDecision(d, st.windows, began);
    }
    return std::nullopt;
  }
  static std::pair<double, float> touchDistance(const Note &note, float rectX,
                                                double delta) {
    const float position = rectX + touchWidth / 2;
    const float center = note.position + note.width / 2;
    return {std::abs(delta),
            std::abs(position - center) / (note.width + touchWidth)};
  }

  // The press owns one chart time before any head is scored. A successful
  // head still describes the position of its group even after scoring.
  std::optional<float> resolveBottomHeadTime(float rectX, bool includeTaps) {
    using Distance = std::pair<double, float>;
    enum class HoldContact { Direct, Fringe, Miss };
    struct Head {
      float time;
      Distance distance;
    };
    std::optional<Head> tap;
    std::optional<Head> hold;
    auto bestContact = HoldContact::Miss;
    const float position = rectX + touchWidth / 2;
    const auto track = judgments_.track(NoteSide::Center);
    visitTouchNotes(
        NoteSide::Center, rectX,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Hold &&
              !(includeTaps && note.type == NoteType::Tap)) {
            return;
          }
          const bool inHitWindow = std::abs(delta) <= st.windows.good;
          const auto result = track[index].result;
          if (result && (*result == Judgment::Miss || !inHitWindow)) {
            return;
          }
          const Head head{note.time, touchDistance(note, rectX, delta)};
          if (note.type == NoteType::Tap) {
            if (!tap || head.distance < tap->distance) {
              tap = head;
            }
            return;
          }
          // Prefer a playable Hold under the press to a neighboring Hold
          // reached by the fringe of the touch rectangle.
          const bool inside = position >= note.position &&
                              position <= note.position + note.width;
          const auto contact = !inHitWindow ? HoldContact::Miss
                               : inside     ? HoldContact::Direct
                                            : HoldContact::Fringe;
          if (!hold || std::pair{contact, head.distance} <
                           std::pair{bestContact, hold->distance}) {
            bestContact = contact;
            hold = head;
          }
        },
        /*includeJudged=*/true);
    if (hold && (!tap || hold->distance < tap->distance ||
                 (hold->distance == tap->distance && hold->time < tap->time))) {
      return hold->time;
    }
    return tap ? std::optional{tap->time} : std::nullopt;
  }

  void judgeBottomPress(const BottomPress &press) {
    const bool scopeTaps = st.gameOptions().preferClosestTapInLane;
    visitTouchNotes(NoteSide::Center, press.rectX,
                    [&](std::size_t index, const Note &note, double delta) {
                      const bool scopedHead =
                          note.type == NoteType::Hold ||
                          (scopeTaps && note.type == NoteType::Tap);
                      if (scopedHead && note.time != press.headTime) {
                        return;
                      }
                      if (const auto decision = touchDecision(
                              NoteSide::Center, note.type, delta, true)) {
                        applyDecision(NoteSide::Center, index, note, *decision,
                                      !scopedHead);
                      }
                    });
  }

  auto closestTouchNote(NoteSide side, float rectX, bool tapsOnly = false) {
    const Note *closest = nullptr;
    std::pair<double, float> distance;
    visitTouchNotes(side, rectX, [&](std::size_t, const Note &note, double d) {
      const bool eligible =
          tapsOnly ? note.type == NoteType::Tap
                   : touchDecision(side, note.type, d, true).has_value();
      if (!eligible) {
        return;
      }
      const auto candidate = touchDistance(note, rectX, d);
      if (!closest || candidate < distance) {
        closest = &note;
        distance = candidate;
      }
    });
    return std::pair{closest, distance};
  }
  void judgeTouch(NoteSide side, float rectX, bool began,
                  std::optional<float> overlapTime = std::nullopt) {
    auto tapTime = overlapTime;
    if (began && !tapTime && st.gameOptions().preferClosestTapInLane) {
      if (const auto *tap =
              closestTouchNote(side, rectX, /*tapsOnly=*/true).first) {
        tapTime = tap->time;
      }
    }
    visitTouchNotes(
        side, rectX, [&](std::size_t index, const Note &note, double d) {
          const auto targetTime =
              note.type == NoteType::Tap ? tapTime : overlapTime;
          if (targetTime && note.time != *targetTime) {
            return;
          }
          if (const auto decision = touchDecision(side, note.type, d, began)) {
            applyDecision(side, index, note, *decision, !overlapTime);
          }
        });
  }
  void processTouchLane(NoteSide side, std::span<const WorldTouch> samples) {
    for (const auto &touch : samples) {
      if (side == NoteSide::Center && touch.bottomPress) {
        judgeBottomPress(*touch.bottomPress);
      } else if (const auto rect = touchRect(side, touch)) {
        judgeTouch(side, *rect, touch.began);
      }
    }
  }

  void updateMixerSlider(NoteSide side, std::span<const WorldTouch> samples) {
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
  }

  void processMixer(NoteSide side, std::span<const WorldTouch> samples) {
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
  }

  static NoteSide padSide(const WorldTouch &touch) {
    return touch.point.x < 0 ? NoteSide::Left : NoteSide::Right;
  }
  std::optional<float> padRect(NoteSide side, const WorldTouch &touch) {
    const auto region =
        side == NoteSide::Left ? st.chart.leftRegion : st.chart.rightRegion;
    return region == RegionType::Pad ? touchRect(side, touch) : std::nullopt;
  }
  bool processPress(const WorldTouch &touch, bool deferContested) {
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
    if (touch.bottomPress) {
      judgeBottomPress(*touch.bottomPress);
    } else if (centerRect) {
      judgeTouch(NoteSide::Center, *centerRect, true, closestTime);
    }
    if (sideRect) {
      judgeTouch(side, *sideRect, true, closestTime);
    }
    return true;
  }

  void processSample(std::span<const WorldTouch> samples) {
    guard = {};
    const bool resolveOverlap =
        !st.gameOptions().preferBottomInOverlap &&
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
  }

  void judgeSamples(std::span<WorldTouch> touches, Uint64 frameTime) {
    const double barsPerSecond = st.chart.barPerMin / 60.0 * st.gameRate();
    const auto barsAt = [&](Uint64 time) {
      return st.nowBars - static_cast<double>(frameTime - time) /
                              SDL_NS_PER_SECOND * barsPerSecond;
    };
    // Freeze bottom press ranges before any input in this frame scores.
    for (auto &touch : touches) {
      if (!touch.began || padRect(padSide(touch), touch)) {
        continue;
      }
      if (const auto rect = touchRect(NoteSide::Center, touch)) {
        sampleBars = barsAt(touch.timestamp);
        touch.bottomPress = BottomPress{
            *rect, resolveBottomHeadTime(
                       *rect, st.gameOptions().preferClosestTapInLane)};
      }
    }

    auto samples = std::span<const WorldTouch>(touches);
    while (!samples.empty() && samples.front().timestamp < frameTime) {
      const auto time = samples.front().timestamp;
      const auto end =
          std::ranges::find_if(samples, [time](const auto &sample) {
            return sample.timestamp != time;
          });
      const auto count = static_cast<std::size_t>(end - samples.begin());
      sampleBars = barsAt(time);
      processSample(samples.first(count));
      samples = samples.subspan(count);
    }
    sampleBars = st.nowBars;
    processSample(samples);
  }

  void releaseMixers(const PointerInput &input) {
    for (auto &captured : mixerPointers_) {
      if (captured && std::ranges::find(input.active(), *captured,
                                        &PointerInput::Pointer::id) ==
                          input.active().end()) {
        captured.reset();
      }
    }
  }

  void sustainHolds(const PointerInput &input, double dt) {
    for (auto hold = holds_.begin(); hold != holds_.end();) {
      const auto notes = notesFor(st.chart, hold->side);
      const auto &tail = notes[hold->tailIndex];
      if (tail.type != NoteType::Sub ||
          judgments_.track(hold->side)[hold->tailIndex].result) {
        hold = holds_.erase(hold);
        continue;
      }
      if (st.nowBars >= tail.time - st.windows.perfect) {
        const auto event = judgments_.judge(hold->side, hold->tailIndex,
                                            st.nowBars, Judgment::Perfect);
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
            return sideHitRegion(RegionType::Pad, hold->side, point.x,
                                 point.y) &&
                   touchRectOverlapsNote(head, sideTouchRectX(point.y, 0.f),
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
      const auto event =
          judgments_.judge(hold->side, hold->tailIndex, st.nowBars, grade);
      if (event && event->result != Judgment::Miss) {
        st.audio.hitSound().play(event->type);
      }
      hold = holds_.erase(hold);
    }
  }
};

void ManualJudgment::reset() {
  holds_.clear();
  mixerPointers_.fill(std::nullopt);
}

void ManualJudgment::process(AppState &st, JudgmentRun &judgments,
                             FieldRenderer &field, const PointerInput &input,
                             double dt, Uint64 frameTime) {
  Frame frame{st, judgments, field, holds_, mixerPointers_, st.nowBars};
  auto touches = frameTouches(st.render, input, frameTime);
  frame.judgeSamples(touches, frameTime);
  frame.releaseMixers(input);
  frame.sustainHolds(input, dt);
}

} // namespace dnx
