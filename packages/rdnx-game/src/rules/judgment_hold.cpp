#include <algorithm>

#include <dnx/game/geometry.h>
#include <dnx/game/judgment.h>

namespace dnx {
void JudgmentRun::beginHold(const Chart &chart, NoteSide side,
                            std::size_t index) {
  const auto notes = notesFor(chart, side);
  const auto tail = findNoteById(notes, notes[index].subId);
  if (tail != notes.end() && tail->type == NoteType::Sub) {
    holds_.push_back(
        {side, index, static_cast<std::size_t>(tail - notes.begin())});
  }
}

void JudgmentRun::sustainHolds(const JudgmentInput &input, double bars) {
  for (auto hold = holds_.begin(); hold != holds_.end();) {
    const auto side = hold->side;
    const auto notes = notesFor(input.chart, side);
    const auto &tail = notes[hold->tailIndex];
    if (track(side)[hold->tailIndex].result) {
      hold = holds_.erase(hold);
      continue;
    }
    // A held tail completes on entering the Perfect window, even if a frame
    // jumped past the end of the note.
    Judgment grade = Judgment::Perfect;
    double offsetSeconds = 0;
    if (bars < tail.time - windows_.perfect) {
      const auto &head = notes[hold->headIndex];
      const bool overlap = std::ranges::any_of(
          input.pointers.active(), [&](const auto &pointer) {
            if (!canvas::contains(pointer.x, pointer.y)) {
              return false;
            }
            if (side == NoteSide::Center) {
              return pianoHitRegion(pointer.x, pointer.y) &&
                     touchRectOverlapsNote(head, pianoTouchRectX(pointer.x),
                                           touchWidth);
            }
            return sideHitRegion(RegionType::Pad, side, pointer.x, pointer.y) &&
                   touchRectOverlapsNote(head, sideTouchRectX(pointer.y),
                                         touchWidth);
          });

      if (overlap) {
        hold->unheldFrames = 0;
        ++hold;
        continue;
      }

      // Preserve the original two-frame grace and the longer allowance
      // outside Good. The exact Good boundary stays pending for this frame.
      const double remaining = tail.time - bars;
      const double graceFrames = input.dt > 0 ? 1.0 / input.dt / 5.0 : 0.0;

      if (hold->unheldFrames < 2 || remaining == windows_.good ||
          (remaining > windows_.good && hold->unheldFrames <= graceFrames)) {
        ++hold->unheldFrames;
        ++hold;
        continue;
      }

      grade = windows_.grade(remaining);
      const double rate = input.rate > 0 ? input.rate : 1.0;
      offsetSeconds = (bars - tail.time) * barDurationSeconds_ / rate;
    }
    apply({side, hold->tailIndex, grade, bars, NoteType::Sub, offsetSeconds});
    hold = holds_.erase(hold);
  }
}
} // namespace dnx
