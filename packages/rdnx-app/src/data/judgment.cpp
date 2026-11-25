#include "dnx/judgment.h"
#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace dnx {
namespace {
int scaledHealth(int base, int modifier) {
  // CMapPlayer uses single-precision arithmetic and truncates toward zero.
  const auto scaled = static_cast<std::int64_t>(base * (1.f + modifier / 100.f));
  return static_cast<int>(std::clamp<std::int64_t>(
      scaled, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
}
} // namespace

Health::Health(HealthModifiers modifiers)
    : maximum(std::max(1, scaledHealth(baseMaximum, modifiers.max))),
      current(maximum), perfect_(scaledHealth(20, modifiers.perfect)),
      good_(scaledHealth(10, modifiers.good)),
      miss_(scaledHealth(-500, modifiers.miss)) {}

void Health::apply(Judgment judgment) {
  const int delta = judgment == Judgment::Perfect ? perfect_
                    : judgment == Judgment::Good  ? good_
                                                  : miss_;
  current = static_cast<int>(
      std::clamp<std::int64_t>(std::int64_t{current} + delta, 0, maximum));
}

const char *autoModeName(AutoMode mode) {
  switch (mode) {
  case AutoMode::Off:
    return "Off";
  case AutoMode::LeftAuto:
    return "L Auto";
  case AutoMode::RightAuto:
    return "R Auto";
  case AutoMode::LeftRightAuto:
    return "LR Auto";
  case AutoMode::FullAuto:
    return "Full Auto";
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
    // Older settings used this value for autoplay.
    return AutoMode::FullAuto;
  }
  throw std::invalid_argument("Auto mode must be off, l, r, lr or full");
}
void JudgmentRun::reset(const Chart &chart, const JudgeWindows &windows,
                        const AutoPlayOptions &options, bool bleed,
                        HealthModifiers health) {
  bleed_ = bleed;
  health_ = Health(bleed ? health : HealthModifiers{});
  manual_ = {
      options.mode != AutoMode::FullAuto,
      options.mode == AutoMode::Off || options.mode == AutoMode::RightAuto,
      options.mode == AutoMode::Off || options.mode == AutoMode::LeftAuto};
  windows_ = windows;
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
  seek(chart.timeOffset);
}

void JudgmentRun::scheduleJudgments() {
  scheduled_.clear();
  for (std::size_t side = 0; side < notes_.size(); ++side) {
    if (!active_[side]) {
      continue;
    }
    for (std::size_t index = 0; index < notes_[side].size(); ++index) {
      const auto &note = notes_[side][index];
      if (note.type != NoteType::Tap && note.type != NoteType::Chain &&
          note.type != NoteType::Hold && note.type != NoteType::Sub) {
        continue;
      }
      const bool manual = manual_[side];
      scheduled_.push_back(
          {side, index, manual ? Judgment::Miss : Judgment::Perfect,
           manual ? note.time + windows_.miss : note.time, note.type});
    }
  }
  std::ranges::stable_sort(scheduled_, [](const auto &a, const auto &b) {
    if (a.time != b.time) {
      return a.time < b.time;
    }
    return a.result != Judgment::Miss && b.result == Judgment::Miss;
  });
}

void JudgmentRun::seek(double bars) {
  for (auto &track : tracks_) {
    std::ranges::fill(track, NoteJudgment{});
  }
  cursor_ = 0;
  const int total = score_.total;
  score_ = {};
  score_.total = total;
  scheduleJudgments();
  health_.current = health_.maximum;
  combo_ = 0;
  advance(bars);
}

void JudgmentRun::apply(const JudgmentEvent &event) {
  tracks_[event.side][event.index].result = event.result;
  tracks_[event.side][event.index].time = event.time;
  if (bleed_) {
    health_.apply(event.result);
  }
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
      tracks_[side][index].result || failed()) {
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
  return event;
}
std::span<const JudgmentEvent> JudgmentRun::advance(double bars) {
  frameEvents_.clear();
  while (!failed() && cursor_ < scheduled_.size()) {
    const auto &event = scheduled_[cursor_];
    if (event.time > bars || (manual_[event.side] && event.time == bars)) {
      break;
    }
    ++cursor_;
    if (!tracks_[event.side][event.index].result) {
      apply(event);
      frameEvents_.push_back(event);
    }
  }
  return frameEvents_;
}
} // namespace dnx
