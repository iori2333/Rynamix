#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <dnx/chart.h>
#include <dnx/theme.h>

namespace dnx {
struct ImportedEntry {
  std::string name;
  std::string id;
};

struct ImportOutcome {
  std::vector<ImportedEntry> imported;
  std::vector<PackageError> errors;
};

// Installs ZIP archives holding a music package (package.json) or a standalone
// song (song.json) beneath directory. Every archive is extracted and validated
// in staging before it becomes visible to the resource system.
ImportOutcome importMusicArchives(Library &library,
                                  std::span<const std::string> sources,
                                  const std::filesystem::path &directory);
// Installs ZIP archives holding a theme (theme.json) beneath directory.
ImportOutcome importThemeArchives(ThemeCatalog &themes,
                                  std::span<const std::string> sources,
                                  const std::filesystem::path &directory);
} // namespace dnx
