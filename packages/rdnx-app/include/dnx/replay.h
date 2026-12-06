#pragma once

#include "dnx/input.h"
#include "dnx/model.h"
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include <unordered_map>

namespace dnx {
inline constexpr std::size_t maxReplayFrames = 1'000'000;

struct ReplayFrame {
  double bars = 0;
  double dt = 0;
  bool interactive = false;
  bool playing = true;
  // Event timestamps are stored as nanoseconds before this frame.
  std::vector<PointerInput::Event> events;
  std::vector<PointerInput::Pointer> active;
};

struct ReplayScore {
  int score = 0;
  int perfect = 0;
  int good = 0;
  int miss = 0;
  Grade grade = Grade::F;
};

struct ReplayChart {
  std::string songKey; // Includes the music package namespace.
  std::string songId;
  std::string chartId;
  std::string sha256;
  std::string difficulty;
  bool operator==(const ReplayChart &) const = default;
};

// Identifies a song_replay row. Rank records reference the same rows.
enum class ReplayId : std::int64_t {};

struct ReplaySummary {
  ReplayId id{};
  std::int64_t playedAt = 0; // Unix milliseconds.
  ReplayScore result;
  JudgeMode judgeMode = JudgeMode::Default;
};

struct ReplayData {
  ReplayChart chart;
  std::uint32_t chartSignature = 0;
  std::vector<ReplayFrame> frames;
};

struct Replay {
  ReplayData data;
  ReplaySummary summary;
};

std::uint32_t replayChartSignature(const Chart &chart);
std::string replayChartHash(std::span<const std::uint8_t> chartBytes);
bool initializeReplayDatabase(const std::filesystem::path &database);
bool hasReplayCandidates(const std::filesystem::path &database,
                         const ReplayChart &chart);
std::vector<ReplaySummary> listReplays(const std::filesystem::path &database,
                                       const ReplayChart &chart);
std::optional<ReplayData> loadReplay(const std::filesystem::path &database,
                                     const ReplayChart &chart, ReplayId id);
ReplayScore saveReplays(const std::filesystem::path &database,
                 std::span<const Replay> replays,
                 const std::string &rankKey = {});
struct RankReplayScore {
  struct Stage {
    ReplayId replayId;
    ReplayScore score;
  };
  ReplayScore total;
  std::int64_t playedAt = 0;
  std::vector<Stage> stages;
};
std::optional<RankReplayScore>
rankReplayScore(const std::filesystem::path &database,
                const std::string &rankKey);
std::unordered_map<std::string, Grade>
rankReplayGrades(const std::filesystem::path &database);
} // namespace dnx
