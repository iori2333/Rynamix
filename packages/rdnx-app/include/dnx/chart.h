// Library and chart loading through logical resource IDs.
#pragma once

#include "dnx/resources.h"
#include <string>
#include <vector>

#include "dnx/model.h"

namespace dnx {

struct ChartRef {
  std::string file; // relative to SongEntry::dir
  std::string mapId;
  std::string difficulty;
  int level = 0;
};

struct SongEntry {
  std::string dir; // folder name under the songs root
  std::string name;
  std::string genre;
  std::string author;
  float bpm = 0;
  double duration = 0;
  int defaultOrder = 0;
  std::string cover; // relative to dir, empty when absent
  std::string preview;
  std::string audio; // relative to dir, empty when absent

  std::vector<ChartRef> charts;
};

struct Library {
  ResourceId root; // songs root
  std::vector<SongEntry> songs;

  // Resolves a song-relative path into the resource namespace.
  ResourceId resolve(const SongEntry &s, const std::string &rel) const;
};

// Reads library.json beside the songs root, or an explicit index ID.
Library loadLibrary(const ResourceId &root, const ResourceId &indexFile = {});

Chart loadChart(const ResourceId &jsonPath);

} // namespace dnx
