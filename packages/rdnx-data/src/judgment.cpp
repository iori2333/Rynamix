#include "dnx/judgment.h"
#include <algorithm>
#include <limits>
#include <random>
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
  case AutoMode::FullAuto:
    return "FULL AUTO";
  case AutoMode::Test:
    return "TEST";
  }
  std::unreachable();
}
AutoMode parseAutoMode(std::string_view name) {
  if (name == "full") {
    return AutoMode::FullAuto;
  }
  if (name == "test") {
    return AutoMode::Test;
  }
  throw std::invalid_argument("Auto mode must be full or test");
}
void JudgmentRun::reset(const Chart &chart, const JudgeWindows &windows,
                        const AutoPlayOptions &options, bool bleed) {
  bleed_ = bleed;
  events_.clear();
  std::mt19937 random(options.testSeed);
  std::discrete_distribution<int> choose(options.testWeights.begin(),
                                         options.testWeights.end());
  const std::array<std::span<const Note>, 3> lists{chart.notes, chart.notesLeft,
                                                   chart.notesRight};
  const std::array active{true, chart.leftRegion != RegionType::None,
                          chart.rightRegion != RegionType::None};
  for (std::size_t side = 0; side < lists.size(); ++side) {
    tracks_[side].assign(lists[side].size(), {});
    if (!active[side]) {
      continue;
    }
    for (std::size_t index = 0; index < lists[side].size(); ++index) {
      const auto &note = lists[side][index];
      if (note.type != NoteType::Tap && note.type != NoteType::Chain &&
          note.type != NoteType::Hold && note.type != NoteType::Sub) {
        continue;
      }
      const auto result = options.mode == AutoMode::FullAuto
                              ? Judgment::Perfect
                              : static_cast<Judgment>(choose(random));
      const double time =
          note.time + (result == Judgment::Miss ? windows.miss : 0);
      tracks_[side][index].time = time;
      events_.push_back({side, index, result, time, note.type});
    }
  }
  std::ranges::stable_sort(events_, {}, &JudgmentEvent::time);
  seek(chart.timeOffset);
}
void JudgmentRun::seek(double bars) {
  for (auto &track : tracks_) {
    for (auto &note : track) {
      note.result.reset();
    }
  }
  cursor_ = 0;
  score_ = {};
  score_.total = static_cast<int>(events_.size());
  health_ = {};
  combo_ = 0;
  advance(bars);
}
void JudgmentRun::preview(DevelopmentResult result) {
  bleed_ = result == DevelopmentResult::Failed;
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
  seek(-std::numeric_limits<double>::infinity());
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
  const auto first = cursor_;
  while (!failed() && cursor_ < events_.size() &&
         events_[cursor_].time <= bars) {
    const auto &event = events_[cursor_++];
    tracks_[event.side][event.index].result = event.result;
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
  return std::span(events_).subspan(first, cursor_ - first);
}
} // namespace dnx
