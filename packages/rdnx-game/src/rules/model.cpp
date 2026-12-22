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
