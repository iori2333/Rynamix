#include <algorithm>
#include <cstdint>
#include <limits>

#include <dnx/game/model.h>

namespace dnx {
float Chart::lastNoteTime() const {
  float m = 0;
  for (const auto *track : {&notes, &notesLeft, &notesRight}) {
    for (const auto &note : *track) {
      if (note.type != NoteType::Bar) {
        m = std::max(m, note.time);
      }
    }
  }
  return m;
}

RegionType Chart::inferredInitialRegion(NoteSide side) const {
  if (side == NoteSide::Center) {
    return RegionType::Pad;
  }
  const auto &lane = side == NoteSide::Left ? notesLeft : notesRight;
  std::optional<RegionType> firstMode;
  float earliestTime = std::numeric_limits<float>::infinity();
  for (const auto &note : lane) {
    if (const auto req = noteRequiredRegion(note.type)) {
      if (!firstMode || note.time < earliestTime) {
        earliestTime = note.time;
        firstMode = *req;
      }
    }
  }
  return firstMode.value_or(RegionType::None);
}

RegionType Chart::initialRegion(NoteSide side) const {
  if (side == NoteSide::Center) {
    return RegionType::Pad;
  }
  const RegionType declared = declaredRegion(side);
  if (declared == RegionType::Auto) {
    return inferredInitialRegion(side);
  }
  return declared;
}

std::vector<SideModeSwitch> Chart::sideSwitches(NoteSide side) const {
  std::vector<SideModeSwitch> out;
  if (side == NoteSide::Center || declaredRegion(side) != RegionType::Auto) {
    return out;
  }
  const RegionType initial = inferredInitialRegion(side);
  if (initial == RegionType::None) {
    return out;
  }
  const auto &lane = side == NoteSide::Left ? notesLeft : notesRight;
  if (lane.empty()) {
    return out;
  }

  struct TimedMode {
    float time;
    RegionType mode;
  };
  std::vector<TimedMode> events;
  events.reserve(lane.size());
  for (const auto &note : lane) {
    if (const auto req = noteRequiredRegion(note.type)) {
      events.push_back({note.time, *req});
    }
  }
  if (events.empty()) {
    return out;
  }
  std::ranges::stable_sort(events, {}, &TimedMode::time);

  const double barSec = barDurationSeconds();
  const double prepBars = barSec > 0.0 ? 0.20 / barSec : 0.12;

  RegionType cur = initial;
  std::optional<float> prevTime;
  for (const auto &ev : events) {
    if (ev.mode != cur) {
      double switchBar = 0.0;
      if (!prevTime) {
        switchBar = static_cast<double>(ev.time) - prepBars;
      } else {
        const double tPrev = static_cast<double>(*prevTime);
        const double tNext = static_cast<double>(ev.time);
        switchBar = std::max((tPrev + tNext) * 0.5, tNext - prepBars);
      }
      out.push_back({side, prevTime.has_value(), prevTime.value_or(0.f),
                     ev.time, cur, ev.mode, switchBar});
      cur = ev.mode;
    }
    prevTime = ev.time;
  }
  return out;
}

RegionType Chart::regionAt(NoteSide side, double bar) const {
  if (side == NoteSide::Center) {
    return RegionType::Pad;
  }
  const RegionType declared = declaredRegion(side);
  if (declared != RegionType::Auto) {
    return declared;
  }
  RegionType active = inferredInitialRegion(side);
  if (active == RegionType::None) {
    return RegionType::None;
  }
  for (const auto &sw : sideSwitches(side)) {
    if (bar >= sw.switchBar - 1e-6) {
      active = sw.toRegion;
    } else {
      break;
    }
  }
  return active;
}

bool Chart::laneEverActive(NoteSide side) const {
  return side == NoteSide::Center || initialRegion(side) != RegionType::None;
}

bool Chart::laneEverRegion(NoteSide side, RegionType type) const {
  if (side == NoteSide::Center) {
    return type == RegionType::Pad;
  }
  const RegionType declared = declaredRegion(side);
  if (declared != RegionType::Auto) {
    return declared == type;
  }
  const RegionType initial = inferredInitialRegion(side);
  if (initial == RegionType::None) {
    return type == RegionType::None;
  }
  if (initial == type) {
    return true;
  }
  const auto &lane = side == NoteSide::Left ? notesLeft : notesRight;
  return std::ranges::any_of(lane, [type](const Note &n) {
    return noteRequiredRegion(n.type) == type;
  });
}

bool Chart::laneHasMixedModes(NoteSide side) const {
  if (side == NoteSide::Center || declaredRegion(side) != RegionType::Auto) {
    return false;
  }
  return laneEverRegion(side, RegionType::Mixer) &&
         laneEverRegion(side, RegionType::Pad);
}

std::optional<SideModeSwitch> Chart::nextSideSwitch(NoteSide side,
                                                    double bar) const {
  for (const auto &sw : sideSwitches(side)) {
    if (sw.switchBar > bar + 1e-6) {
      return sw;
    }
  }
  return std::nullopt;
}

JudgeWindows JudgeWindows::forLevel(LevelName lv) {
  switch (lv) {
  case LevelName::Basic:
    return {.0625f, .125f, .15625f};
  case LevelName::Normal:
    return {.0390625f, .125f, .15625f};
  default:
    return {}; // HARD / MEGA / GIGA share the default windows.
  }
}

JudgeWindows JudgeWindows::forDifficulty(std::string_view difficulty) {
  difficulty = canonicalDifficulty(difficulty);
  return forLevel(difficulty == "BASIC"    ? LevelName::Basic
                  : difficulty == "NORMAL" ? LevelName::Normal
                                           : LevelName::Hard);
}

JudgeWindows JudgeWindows::scaledForTempo(float barPerMin,
                                          JudgeMode mode) const {
  if (mode == JudgeMode::Strict) {
    const float barsPerSecond = barPerMin / 60.f;
    return {static_cast<float>(strictPerfectSeconds) * barsPerSecond,
            .110f * barsPerSecond, .160f * barsPerSecond};
  }
  const float reference =
      mode == JudgeMode::Fixed ? 40.f : std::clamp(barPerMin, 30.f, 40.f);
  if (barPerMin == reference) {
    return *this;
  }
  return {perfect * barPerMin / reference, good * barPerMin / reference,
          miss * barPerMin / reference};
}

namespace {
int scaledHealth(int base, int modifier) {
  // CMapPlayer uses single-precision arithmetic and truncates toward zero.
  const auto scaled =
      static_cast<std::int64_t>(base * (1.f + modifier / 100.f));
  return static_cast<int>(
      std::clamp<std::int64_t>(scaled, std::numeric_limits<int>::min(),
                               std::numeric_limits<int>::max()));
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

Judgment Score::worstJudgment() const {
  if (miss > 0) {
    return Judgment::Miss;
  }
  if (good > 0) {
    return Judgment::Good;
  }
  return Judgment::Perfect;
}

int Score::value() const {
  constexpr int kPerfectWeight = 920000;
  constexpr int kGoodWeight = 552000;
  constexpr int kComboWeight = 80000;
  // Full-perfect, full-combo = 1,000,000. Full-good, full-combo = 632,000.

  if (total <= 0) {
    return 0;
  }
  const auto base = (std::int64_t{perfect} * kPerfectWeight +
                     std::int64_t{comboPeak} * kComboWeight) /
                    total;
  return static_cast<int>(base) +
         static_cast<int>(static_cast<float>(kGoodWeight) * good / total);
}

// CGameSetting::getGrade @ 0x136b2bc
Grade Score::gradeForValue(int s) {
  if (s > 999999) {
    return Grade::O;
  }

  if (s > 980000) {
    return Grade::Y;
  }

  if (s > 950000) {
    return Grade::X;
  }

  if (s > 900000) {
    return Grade::S;
  }

  if (s > 800000) {
    return Grade::A;
  }

  if (s > 700000) {
    return Grade::B;
  }

  if (s > 600000) {
    return Grade::C;
  }

  if (s > 500000) {
    return Grade::D;
  }

  if (s > 400000) {
    return Grade::E;
  }

  return Grade::F;
}
} // namespace dnx
