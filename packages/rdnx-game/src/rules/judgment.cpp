#include <algorithm>

#include <dnx/game/judgment.h>

namespace dnx {
void JudgmentRun::reset(const Chart &chart, const JudgeWindows &windows,
                        const AutoPlayOptions &options, bool bleed,
                        HealthModifiers health) {
  bleed_ = bleed;
  health_ = Health(bleed ? health : HealthModifiers{});
  autoplay_ = options;
  barDurationSeconds_ = chart.barDurationSeconds();
  windows_ = windows;
  scheduled_.clear();

  // Keep enough scratch space for simultaneous presses and active fingers.
  if (options.mode != AutoMode::FullAuto) {
    touches_.reserve(20);
  }

  holds_.reserve(10);
  frameEvents_.reserve(10);

  for (const auto side : noteSides) {
    const auto notes = notesFor(chart, side);
    tracks_[static_cast<std::size_t>(side)].resize(notes.size());

    if (!chart.laneEverActive(side)) {
      continue;
    }

    const bool automatic = autoplay_.automatic(side);

    for (std::size_t index = 0; index < notes.size(); ++index) {
      const auto &note = notes[index];
      if (note.type != NoteType::Tap && note.type != NoteType::Chain &&
          note.type != NoteType::Hold && note.type != NoteType::Sub) {
        continue;
      }
      if (side != NoteSide::Center &&
          chart.regionAt(side, note.time) == RegionType::None) {
        continue;
      }
      const double time = note.time;
      scheduled_.push_back(
          {side, index, automatic ? Judgment::Perfect : Judgment::Miss,
           automatic ? time : time + windows_.miss, note.type});
    }
  }

  // At a shared deadline Auto is due while the manual Miss is still pending.
  std::ranges::stable_sort(scheduled_, [](const auto &a, const auto &b) {
    if (a.time != b.time) {
      return a.time < b.time;
    }
    return a.result != Judgment::Miss && b.result == Judgment::Miss;
  });
  seek(chart.timeOffset);
}

void JudgmentRun::seek(double bars) {
  for (auto &track : tracks_) {
    std::ranges::fill(track, NoteJudgment{});
  }
  cursor_ = 0;
  holds_.clear();
  score_ = {};
  score_.total = static_cast<int>(scheduled_.size());
  health_.current = health_.maximum;
  combo_ = 0;
  advance(bars);
}

bool JudgmentRun::apply(const JudgmentEvent &event) {
  auto &note = tracks_[static_cast<std::size_t>(event.side)][event.index];

  if (failed() || note.result) {
    return false;
  }

  note.result = event.result;
  note.time = event.time;

  if (bleed_) {
    health_.apply(event.result);
  }

  switch (event.result) {
  case Judgment::Perfect:
    ++score_.perfect;
    if (event.offsetSeconds < -Score::perfectTimingThresholdSeconds) {
      ++score_.perfectFast;
    } else if (event.offsetSeconds > Score::perfectTimingThresholdSeconds) {
      ++score_.perfectSlow;
    }
    ++combo_;
    break;
  case Judgment::Good:
    ++score_.good;
    if (event.offsetSeconds < 0) {
      ++score_.goodFast;
    } else if (event.offsetSeconds > 0) {
      ++score_.goodSlow;
    }
    ++combo_;
    break;
  case Judgment::Miss:
    ++score_.miss;
    combo_ = 0;
    break;
  }

  score_.comboPeak = std::max(score_.comboPeak, combo_);
  frameEvents_.push_back(event);
  return true;
}

std::span<const JudgmentEvent>
JudgmentRun::advance(double bars, const JudgmentInput *input) {
  frameEvents_.clear();
  // Timestamped samples in this frame may still beat a crossed deadline.
  if (input && !failed() && autoplay_.mode != AutoMode::FullAuto) {
    judge(*input, bars);
  }
  while (!failed() && cursor_ < scheduled_.size()) {
    const auto &event = scheduled_[cursor_];
    if (event.time > bars ||
        (event.result == Judgment::Miss && event.time == bars)) {
      break;
    }
    ++cursor_;
    apply(event);
  }
  return frameEvents_;
}
} // namespace dnx
