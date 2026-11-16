// Chart loading.
//
// The viewer never walks the song tree itself. `tools/extract/build_library.py`
// writes `assets/Dynamix_3.20.01_extracted/library.json` once, listing every
// song, its media and its charts. That keeps startup to a single 380 KB read
// instead of 537 directory listings plus 1806 chart parses, and sidesteps the
// fact that narrow-character std::filesystem paths cannot address non-ANSI
// names like "Anökumene" on Windows.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "dnx/model.h"

namespace dnx {

struct ChartRef {
    std::string file;        // relative to SongEntry::dir
    std::string mapId;
    std::string difficulty;
    int level = 0;
};

struct SongEntry {
    std::string dir;         // folder name under the songs root
    std::string name;
    std::string genre;
    std::string author;
    float bpm = 0;
    double duration = 0;
    int defaultOrder = 0;
    std::string cover;       // relative to dir, empty when absent
    std::string preview;
    std::string audio;       // relative to dir, empty when absent

    std::vector<ChartRef> charts;
};

struct Library {
    std::filesystem::path root;   // songs root
    std::vector<SongEntry> songs;

    // Resolves a song-relative path to an absolute one.
    std::filesystem::path resolve(const SongEntry& s, const std::string& rel) const;
};

// Reads <root>/../library.json (or an explicit indexFile).
Library loadLibrary(const std::filesystem::path& root,
                                   const std::filesystem::path& indexFile = {});

Chart loadChart(const std::filesystem::path& jsonPath);

}  // namespace dnx
