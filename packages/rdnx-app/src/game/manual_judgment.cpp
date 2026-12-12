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

struct WorldTouch {
  PointerInput::Id id;
  WorldPoint point;
  bool began;
  Uint64 timestamp;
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

std::optional<Judgment>
pianoChainGrade(double delta, const JudgeWindows &windows, bool began) {
  if (delta < 0) {
    if (!began && delta >= -windows.perfect) {
      return std::nullopt;
    }
    return windowGrade(-delta, windows);
  }
  if (delta <= windows.perfect * (began ? 1 : .5)) {
    return Judgment::Perfect;
  }
  return std::nullopt;
}

std::optional<Judgment> mixerGrade(double delta, const JudgeWindows &windows) {
  if (delta < 0) {
    return windowGrade(-delta, windows);
  }
  if (delta <= windows.perfect) {
    return Judgment::Perfect;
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

  void scoreNote(NoteSide side, std::size_t index, const Note &note,
                 Judgment grade) {
    const auto event = judgments_.judge(side, index, sampleBars, grade);
    if (!event) {
      return;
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
  std::optional<Judgment> pressGrade(NoteSide side, NoteType type,
                                     double delta) const {
    if (type == NoteType::Tap || type == NoteType::Hold) {
      return windowGrade(std::abs(delta), st.windows);
    }
    if (type == NoteType::Chain && side == NoteSide::Center) {
      return pianoChainGrade(delta, st.windows, true);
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

  // An early Miss still marks the position the player may press on time.
  static bool describesRange(const Note &note, const NoteJudgment &judgment) {
    return judgment.result != Judgment::Miss || judgment.time < note.time;
  }

  static bool touchCenterInside(const Note &note, float rectX) {
    const float position = rectX + touchWidth / 2;
    return position >= note.position && position <= note.position + note.width;
  }

  const Note *orderedTap(NoteSide side, float rectX) {
    const Note *playable = nullptr;
    const Note *miss = nullptr;
    const Note *reference = nullptr;
    const auto track = judgments_.track(side);
    visitTouchNotes(
        side, rectX,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Tap) {
            return;
          }
          const auto &judgment = track[index];
          if (std::abs(delta) <= st.windows.good) {
            if (!judgment.result && !playable) {
              playable = &note;
            } else if (judgment.result && !reference &&
                       describesRange(note, judgment)) {
              reference = &note;
            }
          } else if (!judgment.result && !miss) {
            miss = &note;
          }
        },
        /*includeJudged=*/true);
    if (playable) {
      return playable;
    }
    return reference && miss && miss->time > sampleBars ? reference : miss;
  }

  const Note *resolveHold(NoteSide side, float rectX) {
    enum class HoldContact { Direct, Fringe, Miss };
    const Note *hold = nullptr;
    std::pair<HoldContact, std::pair<double, float>> best;
    const auto track = judgments_.track(side);
    visitTouchNotes(
        side, rectX,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Hold) {
            return;
          }
          const bool inHitWindow = std::abs(delta) <= st.windows.good;
          const auto &judgment = track[index];
          if (judgment.result &&
              (!inHitWindow || !describesRange(note, judgment))) {
            return;
          }
          // A playable Hold under the press outranks a grazed Hold.
          const auto contact = !inHitWindow ? HoldContact::Miss
                               : touchCenterInside(note, rectX)
                                   ? HoldContact::Direct
                                   : HoldContact::Fringe;
          const auto rank =
              std::pair{contact, touchDistance(note, rectX, delta)};
          if (!hold || rank < best) {
            hold = &note;
            best = rank;
          }
        },
        /*includeJudged=*/true);
    return hold;
  }

  auto pressDistance(const Note &note, float rectX) const {
    return touchDistance(note, rectX, note.time - sampleBars);
  }

  const Note *resolveLanePress(NoteSide side, float rectX) {
    const auto *tap = orderedTap(side, rectX);
    const auto *selected = tap;
    const auto consider = [&](const Note &note) {
      if (!selected ||
          pressDistance(note, rectX) < pressDistance(*selected, rectX)) {
        selected = &note;
      }
    };
    if (const auto *hold = resolveHold(side, rectX)) {
      consider(*hold);
    }
    if (side == NoteSide::Center) {
      const auto track = judgments_.track(side);
      // Tap needs a fresh press, while Chain can also use a sliding contact.
      if (tap && selected == tap && touchCenterInside(*tap, rectX) &&
          std::abs(tap->time - sampleBars) <= st.windows.perfect &&
          !track[tap - notesFor(st.chart, side).data()].result) {
        return tap;
      }
      const Note *recentChain = nullptr;
      visitTouchNotes(
          side, rectX,
          [&](std::size_t index, const Note &note, double delta) {
            if (note.type != NoteType::Chain ||
                !pianoChainGrade(delta, st.windows, true)) {
              return;
            }
            const auto &judgment = track[index];
            if (!judgment.result) {
              consider(note);
            } else if (std::abs(delta) <= st.windows.good &&
                       describesRange(note, judgment)) {
              recentChain = &note;
            }
          },
          /*includeJudged=*/true);
      if (recentChain && selected &&
          selected->time - sampleBars > st.windows.good) {
        return recentChain;
      }
    }
    return selected;
  }

  void scorePressRange(NoteSide side, float rectX, float time) {
    visitTouchNotes(
        side, rectX, [&](std::size_t index, const Note &note, double delta) {
          if (note.time == time) {
            if (const auto grade = pressGrade(side, note.type, delta)) {
              scoreNote(side, index, note, *grade);
            }
          }
        });
  }

  void scoreChainContact(float rectX) {
    visitTouchNotes(NoteSide::Center, rectX,
                    [&](std::size_t index, const Note &note, double delta) {
                      if (note.type == NoteType::Chain) {
                        if (const auto grade =
                                pianoChainGrade(delta, st.windows, false)) {
                          scoreNote(NoteSide::Center, index, note, *grade);
                        }
                      }
                    });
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
      if (const auto grade = mixerGrade(d, st.windows)) {
        scoreNote(side, index, note, *grade);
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
    const auto *center =
        centerRect ? resolveLanePress(NoteSide::Center, *centerRect) : nullptr;
    const auto *pad = sideRect ? resolveLanePress(side, *sideRect) : nullptr;
    if (center && pad && deferContested) {
      return false;
    }

    // One press owns a single chart time, including when both lanes overlap.
    const auto *selected = center;
    if (pad && (!center || pressDistance(*pad, *sideRect) <
                               pressDistance(*center, *centerRect))) {
      selected = pad;
    }
    if (selected) {
      if (centerRect) {
        scorePressRange(NoteSide::Center, *centerRect, selected->time);
      }
      if (sideRect) {
        scorePressRange(side, *sideRect, selected->time);
      }
    }
    return true;
  }

  void processSample(std::span<const WorldTouch> samples) {
    const bool multiplePresses =
        std::ranges::count(samples, true, &WorldTouch::began) > 1;
    std::vector<const WorldTouch *> contested;
    for (const auto &touch : samples) {
      if (touch.began && !processPress(touch, multiplePresses)) {
        contested.push_back(&touch);
      }
    }
    // Resolve presses with a single reachable lane before the shared region.
    for (const auto *touch : contested) {
      processPress(*touch, false);
    }
    for (const auto &touch : samples) {
      // A stationary sample accompanying a press must not open another group.
      if (touch.began || std::ranges::any_of(samples, [&](const auto &press) {
            return press.began && press.id == touch.id &&
                   press.point.x == touch.point.x &&
                   press.point.y == touch.point.y;
          })) {
        continue;
      }
      if (const auto rect = touchRect(NoteSide::Center, touch)) {
        scoreChainContact(*rect);
      }
    }
    if (st.chart.leftRegion == RegionType::Mixer) {
      processMixer(NoteSide::Left, samples);
    }
    if (st.chart.rightRegion == RegionType::Mixer) {
      processMixer(NoteSide::Right, samples);
    }
  }

  void judgeSamples(std::span<const WorldTouch> samples, Uint64 frameTime) {
    const double barsPerSecond = st.chart.barPerMin / 60.0 * st.gameRate();
    while (!samples.empty() && samples.front().timestamp < frameTime) {
      const auto time = samples.front().timestamp;
      const auto end =
          std::ranges::find_if(samples, [time](const auto &sample) {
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
  const auto touches = frameTouches(st.render, input, frameTime);
  frame.judgeSamples(touches, frameTime);
  frame.releaseMixers(input);
  frame.sustainHolds(input, dt);
}

} // namespace dnx
