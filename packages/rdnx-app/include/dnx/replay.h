#pragma once

#include "dnx/input.h"
#include "dnx/model.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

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

enum class ReplayId : std::int64_t {};

struct ReplaySummary {
  ReplayId id{};
  std::int64_t playedAt = 0; // Unix milliseconds.
  ReplayScore result;
  JudgeMode judgeMode = JudgeMode::Default;
};

struct Replay {
  ReplayChart chart;
  std::uint32_t chartSignature = 0;
  ReplaySummary summary;
  double rate = 1;
  std::vector<ReplayFrame> frames;
};

std::uint32_t replayChartSignature(const Chart &chart);
std::string replayChartHash(std::span<const std::uint8_t> chartBytes);
bool createReplayDatabaseIfMissing(const std::filesystem::path &database);
bool hasReplayCandidates(const std::filesystem::path &database,
                         const ReplayChart &chart);
std::vector<ReplaySummary> listReplays(const std::filesystem::path &database,
                                       const ReplayChart &chart);
std::optional<Replay> loadReplay(const std::filesystem::path &database,
                                 const ReplayChart &chart, ReplayId id);
void saveReplay(const std::filesystem::path &database, const Replay &replay);
} // namespace dnx
