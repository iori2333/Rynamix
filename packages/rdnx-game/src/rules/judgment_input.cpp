#include <algorithm>
#include <cmath>
#include <span>
#include <utility>

#include <dnx/game/geometry.h>
#include <dnx/game/judgment.h>

namespace dnx {
void JudgmentRun::collectTouches(const PointerFrame &input,
                                 std::uint64_t frameTime) {
  touches_.clear();
  for (const auto &event : input.events()) {
    if ((event.phase == PointerFrame::Phase::Down ||
         event.phase == PointerFrame::Phase::Move) &&
        canvas::contains(event.x, event.y)) {
      touches_.push_back(
          {event.id,
           {event.x, event.y},
           event.phase == PointerFrame::Phase::Down,
           event.timestamp ? std::min(event.timestamp, frameTime) : frameTime});
    }
  }
  for (const auto &pointer : input.active()) {
    if (canvas::contains(pointer.x, pointer.y)) {
      touches_.push_back(
          {pointer.id, {pointer.x, pointer.y}, false, frameTime});
    }
  }
  if (!std::ranges::is_sorted(touches_, {}, &TouchSample::timestamp)) {
    std::ranges::stable_sort(touches_, {}, &TouchSample::timestamp);
  }
}

namespace {

// Mixer and a fresh press share the full early window. Sliding across
// piano Chains only catches the first half of it and skips recent late hits.
enum class ChainContact { Press, Slide, Mixer };

std::optional<Judgment> chainGrade(double delta, const JudgeWindows &windows,
                                   ChainContact contact) {
  const bool sliding = contact == ChainContact::Slide;
  if (delta < 0) {
    if (sliding && delta >= -windows.perfect) {
      return std::nullopt;
    }
    return windows.grade(delta);
  }
  if (delta <= windows.perfect * (sliding ? .5 : 1)) {
    return Judgment::Perfect;
  }
  return std::nullopt;
}

} // namespace

struct JudgmentRun::InputFrame {
  JudgmentRun &run;
  const JudgmentInput &input;
  double sampleBars = 0;

  void scoreNote(NoteSide side, std::size_t index, const Note &note,
                 Judgment grade, bool timed = true) {
    const double rate = input.rate > 0 ? input.rate : 1.0;
    const double offsetSeconds =
        timed ? (sampleBars - note.time) * run.barDurationSeconds_ / rate : 0.0;
    if (run.apply({side, index, grade, sampleBars, note.type, offsetSeconds}) &&
        note.type == NoteType::Hold && grade != Judgment::Miss) {
      run.beginHold(input.chart, side, index);
    }
  }

  std::optional<float> padTouchRect(NoteSide side, Point point) const {
    if (!run.manual(side) ||
        input.chart.regionAt(side, sampleBars) != RegionType::Pad) {
      return std::nullopt;
    }
    return padTouchRectX(side, point);
  }

  void visitTouchNotes(NoteSide side, float rectX, RegionType requiredRegion,
                       auto visit, bool includeJudged = false,
                       float width = touchWidth) {
    const auto notes = notesFor(input.chart, side);
    const auto track = run.track(side);
    const auto first = std::ranges::lower_bound(
        notes, sampleBars - run.windows_.miss, {}, &Note::time);
    for (std::size_t index = first - notes.begin(); index < notes.size();
         ++index) {
      const auto &note = notes[index];
      const double d = note.time - sampleBars;
      if (d > run.windows_.miss) {
        break;
      }
      if (d < -run.windows_.miss || (!includeJudged && track[index].result) ||
          input.chart.regionAt(side, note.time) != requiredRegion ||
          !touchRectOverlapsNote(note, rectX, width)) {
        continue;
      }
      visit(index, note, d);
    }
  }

  std::optional<Judgment> pressGrade(NoteType type, double delta) const {
    if (type == NoteType::Tap || type == NoteType::Hold) {
      return run.windows_.grade(delta);
    }
    if (type == NoteType::Chain) {
      return chainGrade(delta, run.windows_, ChainContact::Press);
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
    const auto track = run.track(side);
    visitTouchNotes(
        side, rectX, RegionType::Pad,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Tap) {
            return;
          }

          const auto &judgment = track[index];

          if (std::abs(delta) <= run.windows_.good) {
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
    const auto track = run.track(side);
    visitTouchNotes(
        side, rectX, RegionType::Pad,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Hold) {
            return;
          }

          const bool inHitWindow = std::abs(delta) <= run.windows_.good;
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

    const auto track = run.track(side);

    // Tap needs a fresh press, while Chain can also use a sliding contact.
    if (tap && selected == tap && touchCenterInside(*tap, rectX) &&
        std::abs(tap->time - sampleBars) <= run.windows_.perfect &&
        !track[tap - notesFor(input.chart, side).data()].result) {
      return tap;
    }

    const Note *recentChain = nullptr;
    visitTouchNotes(
        side, rectX, RegionType::Pad,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Chain ||
              !chainGrade(delta, run.windows_, ChainContact::Press)) {
            return;
          }
          const auto &judgment = track[index];
          if (!judgment.result) {
            consider(note);
          } else if (std::abs(delta) <= run.windows_.good &&
                     describesRange(note, judgment)) {
            recentChain = &note;
          }
        },
        /*includeJudged=*/true);
    if (recentChain && selected &&
        selected->time - sampleBars > run.windows_.good) {
      return recentChain;
    }

    return selected;
  }

  void scorePressRange(NoteSide side, float rectX, float time) {
    visitTouchNotes(side, rectX, RegionType::Pad,
                    [&](std::size_t index, const Note &note, double delta) {
                      if (note.time == time) {
                        if (const auto grade = pressGrade(note.type, delta)) {
                          scoreNote(side, index, note, *grade);
                        }
                      }
                    });
  }

  void scoreChainContact(NoteSide side, float rectX, ChainContact contact) {
    const bool slide = contact == ChainContact::Slide;
    visitTouchNotes(
        side, rectX, slide ? RegionType::Pad : RegionType::Mixer,
        [&](std::size_t index, const Note &note, double delta) {
          if (note.type != NoteType::Chain) {
            return;
          }
          if (const auto grade = chainGrade(delta, run.windows_, contact)) {
            scoreNote(side, index, note, *grade, *grade == Judgment::Good);
          }
        },
        /*includeJudged=*/false, slide ? touchWidth : mixerTouchWidth);
  }

  void updateMixerSlider(NoteSide side, std::span<const TouchSample> samples) {
    const bool left = side == NoteSide::Left;
    const auto slot = left ? 0 : 1;
    auto &captured = input.mixer.captured[slot];
    for (const auto &sample : samples) {
      if ((captured && sample.id == *captured) ||
          sideHitRegion(RegionType::Mixer, side, sample.point.x,
                        sample.point.y)) {
        input.mixer.positions[slot] = clampMixerSliderY(sample.point.y);
        captured = sample.id;
      }
    }
    // If the side just transitioned into Mixer while a finger is already
    // resting in the Mixer hit region, snap and capture seamlessly.
    if (!captured) {
      for (const auto &pointer : input.pointers.active()) {
        if (sideHitRegion(RegionType::Mixer, side, pointer.x, pointer.y)) {
          input.mixer.positions[slot] = clampMixerSliderY(pointer.y);
          captured = pointer.id;
          break;
        }
      }
    }
  }

  void processMixer(NoteSide side, std::span<const TouchSample> samples) {
    if (!run.manual(side)) {
      return;
    }
    updateMixerSlider(side, samples);
    const float rectX =
        mixerTouchRectX(input.mixer.positions[side == NoteSide::Left ? 0 : 1]);
    scoreChainContact(side, rectX, ChainContact::Mixer);
  }

  static NoteSide padSide(const TouchSample &touch) {
    return touch.point.x < canvas::centerX ? NoteSide::Left : NoteSide::Right;
  }

  bool processPress(const TouchSample &touch, bool deferContested) {
    const auto side = padSide(touch);
    const auto centerRect = padTouchRect(NoteSide::Center, touch.point);
    const auto sideRect = padTouchRect(side, touch.point);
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

  void processSample(std::span<const TouchSample> samples) {
    const bool multiplePresses =
        std::ranges::count(samples, true, &TouchSample::began) > 1;
    std::vector<const TouchSample *> contested;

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
      for (const auto side : noteSides) {
        if (const auto rect = padTouchRect(side, touch.point)) {
          scoreChainContact(side, *rect, ChainContact::Slide);
        }
      }
    }

    if (input.chart.regionAt(NoteSide::Left, sampleBars) == RegionType::Mixer) {
      processMixer(NoteSide::Left, samples);
    } else {
      input.mixer.captured[0].reset();
    }

    if (input.chart.regionAt(NoteSide::Right, sampleBars) ==
        RegionType::Mixer) {
      processMixer(NoteSide::Right, samples);
    } else {
      input.mixer.captured[1].reset();
    }
  }

  void judgeSamples(std::span<const TouchSample> samples, double nowBars) {
    const auto frameTime = input.timestampNs;
    const double barsPerSecond = input.chart.barPerMin / 60.0 * input.rate;
    while (!samples.empty() && samples.front().timestamp < frameTime) {
      const auto time = samples.front().timestamp;
      const auto end =
          std::ranges::find_if(samples, [time](const auto &sample) {
            return sample.timestamp != time;
          });
      const auto count = static_cast<std::size_t>(end - samples.begin());
      sampleBars = nowBars - static_cast<double>(frameTime - time) /
                                 1'000'000'000.0 * barsPerSecond;
      processSample(samples.first(count));
      samples = samples.subspan(count);
    }
    sampleBars = nowBars;
    processSample(samples);
  }

  void releaseMixers() {
    for (auto &captured : input.mixer.captured) {
      if (captured && std::ranges::find(input.pointers.active(), *captured,
                                        &PointerFrame::Pointer::id) ==
                          input.pointers.active().end()) {
        captured.reset();
      }
    }
  }
};

void JudgmentRun::judge(const JudgmentInput &input, double bars) {
  InputFrame frame{*this, input};
  collectTouches(input.pointers, input.timestampNs);
  frame.judgeSamples(touches_, bars);
  frame.releaseMixers();
  sustainHolds(input, bars);
}

} // namespace dnx
