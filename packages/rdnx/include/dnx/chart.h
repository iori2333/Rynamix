// Library and chart loading through logical resource IDs.
#pragma once

#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <dnx/decoration.h>
#include <dnx/game/model.h>
#include <dnx/render/video.h>
#include <dnx/resources.h>
#include <dnx/text.h>

namespace dnx {

struct BgaReference {
  std::string file;
  std::optional<render::VideoLoop> loop;
};

struct ChartMedia {
  std::string cover;
  std::string audio;
  std::string preview;
  float bpm = 0;
  double duration = 0;
  std::optional<BgaReference> bga;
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
  int version = 0;
  std::size_t orderInPackage = 0;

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
  int version = 0;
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
  std::size_t orderInPackage;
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

struct PackageError {
  std::string source, reason;
};

// Without an error collector, invalid packages are reported to the caller.
Library
loadLibrary(const ResourceId &indexFile = ResourceId("packages/index.json"),
            std::vector<PackageError> *errors = nullptr);

class TutorialHints {
public:
  TutorialHints(const nlohmann::json &hints, Language language);
  const std::string &at(double bars) const;

private:
  struct Hint {
    double bar;
    std::string text;
  };

  std::vector<Hint> hints_;
};

struct Tutorial {
  Chart chart;
  TutorialHints hints;
  ResourceId audio;
};

Tutorial loadTutorial(const ResourceId &file, Language language);
Chart loadChart(const ResourceId &jsonPath);
Chart parseChart(std::span<const std::uint8_t> bytes);

} // namespace dnx
