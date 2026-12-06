// Core data structures shared by the viewer.
//
// The numbers here are transcribed from Dynamix 3.20.01's IL2CPP metadata and
// disassembly (see docs/gameplay.md). Each constant names the field it came
// from so the code stays traceable to the original.
#pragma once

#include "dnx/text.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace dnx {

// ---------------------------------------------------------------------------
// Chart data
// ---------------------------------------------------------------------------

enum class NoteType : int {
  Tap = 0, // CMapNoteAsset.m_type
  Hold = 2,
  Chain = 1, // chain head
  Sub = 3,
  Bar = 4,
};

// EMapPlayRegionType
enum class RegionType : int {
  None = 0,
  Mixer = 1,
  Pad = 2,
};

// EMapLevelName
enum class LevelName : int {
  Basic = 0,
  Normal = 1,
  Hard = 2,
  Mega = 3,
  Giga = 4,
  Tera = 5,
  WaveTest = 6,
};

std::string difficultyDisplayName(std::string_view name,
                                  Texts tr = Texts(defaultLanguage));
constexpr std::string_view canonicalDifficulty(std::string_view name) {
  // The replay database and existing song files use BASIC for this level.
  return name == "CASUAL" ? "BASIC" : name;
}

enum class NoteId : int {};
inline constexpr NoteId noNote{-1};

// One note, mirroring CMapNoteAsset.
struct Note {
  NoteId id{};
  NoteType type = NoteType::Tap;
  float time = 0;     // m_time, in BARS (not seconds)
  float position = 0; // m_position, lateral, continuous
  float width = 0;    // m_width
  NoteId subId = noNote;
};

// Mirrors CMapAsset.
struct Chart {
  std::string songId; // m_mapID
  std::string mapId;
  float barPerMin = 0;  // m_barPerMin == BPM / 4
  float timeOffset = 0; // m_timeOffset (bars)
  RegionType leftRegion = RegionType::None;
  RegionType rightRegion = RegionType::None;

  std::vector<Note> notes;
  std::vector<Note> notesLeft;  // m_notesLeft
  std::vector<Note> notesRight; // m_notesRight

  // Metadata joined from song.json (not part of CMapAsset).
  std::string songName;
  std::string author;
  std::string difficulty;
  int level = 0;
  float bpm = 0;

  float barDurationSeconds() const {
    return barPerMin > 0.f ? 60.f / barPerMin : 0.f;
  }
  float lastNoteTime() const {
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
};

// ---------------------------------------------------------------------------
// Judgement windows
//
// CMapPlayer.<load>d__105::MoveNext writes three static floats based on the
// chart's CSongList.MapData.LevelName. CMapPlayer.setMapAsset then rescales
// those bar windows when the chart tempo is outside 120–160 BPM.
// ---------------------------------------------------------------------------
enum class JudgeMode { Default = 0, Fixed = 1, Strict = 2 };

struct JudgeWindows {
  float perfect = 0.0390625f;
  float good = 0.1015625f;
  float miss = 0.15625f;

  static JudgeWindows forLevel(LevelName lv) {
    JudgeWindows w;
    switch (lv) {
    case LevelName::Basic:
      w.perfect = 0.0625f;
      w.good = 0.125f;
      w.miss = 0.15625f;
      break;
    case LevelName::Normal:
      w.perfect = 0.0390625f;
      w.good = 0.125f;
      w.miss = 0.15625f;
      break;
    default: // HARD / MEGA / GIGA share one table
      w.perfect = 0.0390625f;
      w.good = 0.1015625f;
      w.miss = 0.15625f;
      break;
    }
    return w;
  }
  static JudgeWindows forDifficulty(std::string_view difficulty) {
    difficulty = canonicalDifficulty(difficulty);
    return forLevel(difficulty == "BASIC"    ? LevelName::Basic
                    : difficulty == "NORMAL" ? LevelName::Normal
                                             : LevelName::Hard);
  }
  JudgeWindows scaledForTempo(float barPerMin,
                             JudgeMode mode = JudgeMode::Default) const {
    if (mode == JudgeMode::Strict) {
      const float barsPerSecond = barPerMin / 60.f;
      return {.040f * barsPerSecond, .110f * barsPerSecond,
              .160f * barsPerSecond};
    }
    const float reference = mode == JudgeMode::Fixed
                                ? 40.f
                                : std::clamp(barPerMin, 30.f, 40.f);
    if (barPerMin == reference) {
      return *this;
    }
    return {perfect * barPerMin / reference, good * barPerMin / reference,
            miss * barPerMin / reference};
  }
  // Seconds for a given bar rate.
  float perfectSec(float barPerMin) const { return perfect * 60.f / barPerMin; }
  float goodSec(float barPerMin) const { return good * 60.f / barPerMin; }
  float missSec(float barPerMin) const { return miss * 60.f / barPerMin; }
};

// ---------------------------------------------------------------------------
// Scoring
//
// CMapPlayer::set_m_score @ 0x1454710, three independent terms:
//   score = (perfect*920000 + good*552000 + comboPeak*80000) / totalNotes
// ---------------------------------------------------------------------------
enum class Judgment { Perfect, Good, Miss };

struct HealthModifiers {
  int max = 0;
  int perfect = 0;
  int good = 0;
  int miss = 0;
};

struct Health {
  static constexpr int baseMaximum = 10000;
  explicit Health(HealthModifiers modifiers = {});
  void apply(Judgment judgment);
  float fraction() const { return static_cast<float>(current) / maximum; }

  int maximum;
  int current;

private:
  int perfect_;
  int good_;
  int miss_;
};

enum class Grade : char {
  O = 'O',
  Y = 'Y',
  X = 'X',
  S = 'S',
  A = 'A',
  B = 'B',
  C = 'C',
  D = 'D',
  E = 'E',
  F = 'F',
};

constexpr bool gradeAtLeast(Grade value, Grade minimum) {
  constexpr std::string_view order = "FEDCBASXYO";
  const auto actual = order.find(static_cast<char>(value));
  const auto required = order.find(static_cast<char>(minimum));
  return actual != order.npos && required != order.npos && actual >= required;
}

struct Score {
  static constexpr int kPerfectWeight = 920000;
  static constexpr int kGoodWeight = 552000;
  static constexpr int kComboWeight = 80000;
  // Full-perfect, full-combo = 1,000,000. Full-good, full-combo = 632,000.

  int perfect = 0, good = 0, miss = 0, comboPeak = 0, total = 0;

  Judgment worstJudgment() const {
    if (miss > 0) {
      return Judgment::Miss;
    }
    if (good > 0) {
      return Judgment::Good;
    }
    return Judgment::Perfect;
  }

  int value() const {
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
  Grade grade() const { return gradeForValue(value()); }
  static Grade gradeForValue(int s) {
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
};

} // namespace dnx
