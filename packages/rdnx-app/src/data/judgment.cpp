#include "dnx/judgment.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace dnx {
DevelopmentResult parseDevelopmentResult(std::string_view name) {
  if (name == "ap") {
    return DevelopmentResult::AllPerfect;
  }
  if (name == "fc") {
    return DevelopmentResult::FullCombo;
  }
  if (name == "cleared") {
    return DevelopmentResult::Cleared;
  }
  if (name == "failed") {
    return DevelopmentResult::Failed;
  }
  throw std::invalid_argument(
      "Development result must be ap, fc, cleared or failed");
}
const char *autoModeName(AutoMode mode) {
  switch (mode) {
  case AutoMode::Off:
    return "OFF";
  case AutoMode::LeftAuto:
    return "L AUTO";
  case AutoMode::RightAuto:
    return "R AUTO";
  case AutoMode::LeftRightAuto:
    return "LR AUTO";
  case AutoMode::FullAuto:
    return "FULL AUTO";
  }
  std::unreachable();
}
AutoMode parseAutoMode(std::string_view name) {
  if (name == "off") {
    return AutoMode::Off;
  }
  if (name == "l") {
    return AutoMode::LeftAuto;
  }
  if (name == "r") {
    return AutoMode::RightAuto;
  }
  if (name == "lr") {
    return AutoMode::LeftRightAuto;
  }
  if (name == "full") {
    return AutoMode::FullAuto;
  }
  if (name == "test") {
    // Migrate the removed development mode from older settings files.
    return AutoMode::FullAuto;
  }
  throw std::invalid_argument("Auto mode must be off, l, r, lr or full");
}
void JudgmentRun::reset(const Chart &chart, const JudgeWindows &windows,
                        const AutoPlayOptions &options, bool bleed) {
  bleed_ = bleed;
  manual_ = {
      options.mode != AutoMode::FullAuto,
      options.mode == AutoMode::Off || options.mode == AutoMode::RightAuto,
      options.mode == AutoMode::Off || options.mode == AutoMode::LeftAuto};
  windows_ = windows;
  events_.clear();
  frameEvents_.clear();
  score_.total = 0;
  const std::array<std::span<const Note>, 3> lists{chart.notes, chart.notesLeft,
                                                   chart.notesRight};
  const std::array active{true, chart.leftRegion != RegionType::None,
                          chart.rightRegion != RegionType::None};
  active_ = active;
  for (std::size_t side = 0; side < lists.size(); ++side) {
    tracks_[side].assign(lists[side].size(), {});
    notes_[side].clear();
    notes_[side].reserve(lists[side].size());
    for (const auto &note : lists[side]) {
      notes_[side].push_back({note.time, note.type});
      if (active[side] && note.type != NoteType::Tap &&
          note.type != NoteType::Chain && note.type != NoteType::Hold &&
          note.type != NoteType::Sub) {
        continue;
      }
      if (active[side]) {
        ++score_.total;
      }
    }
  }
  rebuildAutoEvents();
  seek(chart.timeOffset);
}

void JudgmentRun::rebuildAutoEvents() {
  events_.clear();
  frameEvents_.clear();
  for (std::size_t side = 0; side < notes_.size(); ++side) {
    if (manual_[side] || !active_[side]) {
      continue;
    }
    for (std::size_t index = 0; index < notes_[side].size(); ++index) {
      const auto &note = notes_[side][index];
      if (note.type != NoteType::Tap && note.type != NoteType::Chain &&
          note.type != NoteType::Hold && note.type != NoteType::Sub) {
        continue;
      }
      tracks_[side][index].time = note.time;
      events_.push_back({side, index, Judgment::Perfect, note.time, note.type});
    }
  }
  std::ranges::stable_sort(events_, {}, &JudgmentEvent::time);
}

void JudgmentRun::seek(double bars) {
  for (auto &track : tracks_) {
    for (auto &note : track) {
      note.result.reset();
    }
  }
  cursor_ = 0;
  const int total = score_.total;
  score_ = {};
  score_.total = total;
  rebuildAutoEvents();
  health_ = {};
  combo_ = 0;
  advance(bars);
}

void JudgmentRun::apply(const JudgmentEvent &event) {
  tracks_[event.side][event.index].result = event.result;
  tracks_[event.side][event.index].time = event.time;
  health_.apply(event.result);
  switch (event.result) {
  case Judgment::Perfect:
    ++score_.perfect;
    ++combo_;
    break;
  case Judgment::Good:
    ++score_.good;
    ++combo_;
    break;
  case Judgment::Miss:
    ++score_.miss;
    combo_ = 0;
    break;
  }
  score_.comboPeak = std::max(score_.comboPeak, combo_);
}

Judgment JudgmentRun::classify(double noteTime, double bars) const {
  const double delta = std::abs(bars - noteTime);
  if (delta <= windows_.perfect) {
    return Judgment::Perfect;
  }
  if (delta <= windows_.good) {
    return Judgment::Good;
  }
  return Judgment::Miss;
}

std::optional<JudgmentEvent>
JudgmentRun::judge(std::size_t side, std::size_t index, double bars) {
  if (side >= notes_.size() || index >= notes_[side].size()) {
    return std::nullopt;
  }
  const auto &note = notes_[side][index];
  if (bars < note.time - windows_.miss || bars > note.time + windows_.miss) {
    return std::nullopt;
  }
  return judge(side, index, bars, classify(note.time, bars));
}

std::optional<JudgmentEvent> JudgmentRun::judge(std::size_t side,
                                                std::size_t index, double bars,
                                                Judgment result) {
  return judge(side, index, bars, std::optional<Judgment>(result));
}

std::optional<JudgmentEvent>
JudgmentRun::judge(std::size_t side, std::size_t index, double bars,
                   const std::optional<Judgment> &result) {
  if (side >= manual_.size() || !manual_[side] || side >= tracks_.size() ||
      !active_[side] || index >= tracks_[side].size() ||
      tracks_[side][index].result) {
    return std::nullopt;
  }
  const auto &note = notes_[side][index];
  if (note.type != NoteType::Tap && note.type != NoteType::Chain &&
      note.type != NoteType::Hold && note.type != NoteType::Sub) {
    return std::nullopt;
  }
  if (!result) {
    return std::nullopt;
  }
  const JudgmentEvent event{side, index, *result, bars, note.type};
  apply(event);
  events_.push_back(event);
  std::ranges::stable_sort(events_, {}, &JudgmentEvent::time);
  cursor_ = static_cast<std::size_t>(
      std::ranges::upper_bound(events_, event.time, {}, &JudgmentEvent::time) -
      events_.begin());
  return event;
}
void JudgmentRun::preview(DevelopmentResult result) {
  bleed_ = result == DevelopmentResult::Failed;
  manual_.fill(false);
  rebuildAutoEvents();
  seek(-std::numeric_limits<double>::infinity());
  for (std::size_t i = 0; i < events_.size(); ++i) {
    auto &event = events_[i];
    event.result = Judgment::Perfect;
    if (result == DevelopmentResult::FullCombo && i == 0) {
      event.result = Judgment::Good;
    }
    if (result == DevelopmentResult::Cleared && i == 0) {
      event.result = Judgment::Miss;
    }
    if (result == DevelopmentResult::Failed && i >= 5) {
      event.result = Judgment::Miss;
    }
  }
  if (result == DevelopmentResult::Failed) {
    const auto count = std::min<std::size_t>(events_.size(), 15);
    for (std::size_t i = 0; i < count; ++i) {
      advance(events_[i].time);
    }
    health_.current = 0;
  } else {
    advance(std::numeric_limits<double>::infinity());
  }
}
std::span<const JudgmentEvent> JudgmentRun::advance(double bars) {
  frameEvents_.clear();
  while (!failed() && cursor_ < events_.size() &&
         events_[cursor_].time <= bars) {
    const auto &event = events_[cursor_++];
    apply(event);
    frameEvents_.push_back(event);
  }
  if (failed()) {
    std::ranges::stable_sort(events_, {}, &JudgmentEvent::time);
    cursor_ = static_cast<std::size_t>(
        std::ranges::upper_bound(events_, bars, {}, &JudgmentEvent::time) -
        events_.begin());
    return frameEvents_;
  }
  for (std::size_t side = 0; side < notes_.size(); ++side) {
    if (!manual_[side] || !active_[side]) {
      continue;
    }
    for (std::size_t index = 0; index < notes_[side].size(); ++index) {
      const auto &note = notes_[side][index];
      if (note.type == NoteType::Sub || tracks_[side][index].result ||
          (note.type != NoteType::Tap && note.type != NoteType::Chain &&
           note.type != NoteType::Hold && note.type != NoteType::Sub)) {
        continue;
      }
      if (bars <= note.time + windows_.miss) {
        continue;
      }
      const JudgmentEvent event{side, index, Judgment::Miss, bars, note.type};
      apply(event);
      events_.push_back(event);
      frameEvents_.push_back(event);
    }
  }
  std::ranges::stable_sort(events_, {}, &JudgmentEvent::time);
  cursor_ = static_cast<std::size_t>(
      std::ranges::upper_bound(events_, bars, {}, &JudgmentEvent::time) -
      events_.begin());
  return frameEvents_;
}
} // namespace dnx
