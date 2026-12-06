// Library and chart loading through logical resource IDs.
#pragma once

#include "dnx/resources.h"
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dnx/model.h"
#include "dnx/decoration.h"

namespace dnx {

struct ChartMedia {
  std::string cover;
  std::string audio;
  std::string preview;
  float bpm = 0;
  double duration = 0;
  std::string bga;
};

struct ChartRef {
  std::string file; // relative to the song directory
  std::string mapId;
  std::string difficulty;
  int level = 0;
  ChartMedia media;
};

struct SongEntry {
  std::string name;
  std::string genre;
  std::string author;
  double defaultOrder = std::numeric_limits<double>::max();

  std::vector<ChartRef> charts;
  std::string id;
  std::optional<std::size_t> packageIndex;
  ResourceId resourceRoot;
  bool hasBga = false;
};

struct MusicPackage {
  std::string id;
  std::string name;
  std::string author;
  std::string version;
  ResourceId songsRoot;
  bool builtIn = true;
};

struct RankStageRef {
  std::string packageId, songId, chartId;
};

struct RankReward {
  std::optional<Grade> grade;
  DecorationCatalog decorations;
};

struct RankEntry {
  std::string id, name;
  std::size_t packageIndex;
  double order;
  int level;
  ResourceId cover, preview;
  std::vector<RankStageRef> stages;
  std::vector<RankReward> rewards;
};

bool applyRankRewards(DecorationCatalog &catalog, const RankEntry &rank,
                      std::optional<Grade> grade,
                      std::vector<std::string> &unlocked);

struct Library {
  ResourceId root; // library resource root
  std::vector<SongEntry> songs;
  std::vector<MusicPackage> packages;
  DecorationCatalog decorations{};
  std::vector<RankEntry> ranks{};

  // Resolves a song-relative path into the resource namespace.
  ResourceId resolve(const SongEntry &s, const std::string &rel) const;
  ResourceId resolveBga(const SongEntry &s, const std::string &rel) const;
  std::string songKey(const SongEntry &song) const;
};

// Reads the catalog and each package's logical song root.
Library
loadLibrary(const ResourceId &indexFile = ResourceId("packages/index.json"));

Chart loadChart(const ResourceId &jsonPath);
Chart parseChart(std::span<const std::uint8_t> bytes);

} // namespace dnx
