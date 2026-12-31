// Shared chart, timing and scoring types.
//
// The numbers here are transcribed from Dynamix 3.20.01's IL2CPP metadata and
// disassembly (see docs/gameplay.md). Each constant names the field it came
// from so the code stays traceable to the original.
#pragma once

#include <array>
#include <cmath>
#include <optional>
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

enum class NoteSide { Center, Left, Right };
inline constexpr std::array noteSides{NoteSide::Center, NoteSide::Left,
                                      NoteSide::Right};

// EMapPlayRegionType (extended with Auto = 3 for note-driven switching)
enum class RegionType : int {
  None = 0,
  Mixer = 1,
  Pad = 2,
  Auto = 3,
};

// Derived side panel mode transition inferred from side-lane note types
// (Chain -> Mixer, Tap/Hold/Sub -> Pad).
struct SideModeSwitch {
  NoteSide side = NoteSide::Left;
  bool hasPrevNote = false;
  float prevNoteTime = 0.f;
  float nextNoteTime = 0.f;
  RegionType fromRegion = RegionType::None;
  RegionType toRegion = RegionType::None;
  double switchBar = 0.0;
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
  static constexpr double minSideSwitchSeconds = 0.35;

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

  float lastNoteTime() const;

  RegionType declaredRegion(NoteSide side) const {
    switch (side) {
    case NoteSide::Left:
      return leftRegion;
    case NoteSide::Right:
      return rightRegion;
    case NoteSide::Center:
      return RegionType::Pad;
    }
    return RegionType::None;
  }

  RegionType inferredInitialRegion(NoteSide side) const;
  RegionType initialRegion(NoteSide side) const;

  static std::optional<RegionType> noteRequiredRegion(NoteType type) {
    switch (type) {
    case NoteType::Chain:
      return RegionType::Mixer;
    case NoteType::Tap:
    case NoteType::Hold:
    case NoteType::Sub:
      return RegionType::Pad;
    case NoteType::Bar:
      return std::nullopt;
    }
    return std::nullopt;
  }

  std::vector<SideModeSwitch> sideSwitches(NoteSide side) const;
  RegionType regionAt(NoteSide side, double bar) const;
  bool laneEverActive(NoteSide side) const;
  bool laneEverRegion(NoteSide side, RegionType type) const;
  bool laneHasMixedModes(NoteSide side) const;
  std::optional<SideModeSwitch> nextSideSwitch(NoteSide side, double bar) const;
};

// ---------------------------------------------------------------------------
// Judgement windows
//
// CMapPlayer.<load>d__105::MoveNext writes three static floats based on the
// chart's CSongList.MapData.LevelName. CMapPlayer.setMapAsset then rescales
// those bar windows when the chart tempo is outside 120–160 BPM.
// ---------------------------------------------------------------------------
enum class Judgment { Perfect, Good, Miss };

struct NoteJudgment {
  std::optional<Judgment> result;
  double time = 0;
};

enum class JudgeMode { Default = 0, Fixed = 1, Strict = 2 };

struct JudgeWindows {
  static constexpr double strictPerfectSeconds = 0.040;

  float perfect = 0.0390625f;
  float good = 0.1015625f;
  float miss = 0.15625f;

  Judgment grade(double delta) const {
    const double distance = std::abs(delta);
    if (distance <= perfect) {
      return Judgment::Perfect;
    }
    return distance <= good ? Judgment::Good : Judgment::Miss;
  }

  static JudgeWindows forLevel(LevelName lv);
  static JudgeWindows forDifficulty(std::string_view difficulty);
  JudgeWindows scaledForTempo(float barPerMin,
                              JudgeMode mode = JudgeMode::Default) const;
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
  static constexpr double perfectTimingThresholdSeconds =
      JudgeWindows::strictPerfectSeconds;

  int perfect = 0, good = 0, miss = 0, comboPeak = 0, total = 0;
  int perfectFast = 0, perfectSlow = 0, goodFast = 0, goodSlow = 0;

  Judgment worstJudgment() const;
  int value() const;
  Grade grade() const { return gradeForValue(value()); }
  static Grade gradeForValue(int s);
};

} // namespace dnx
