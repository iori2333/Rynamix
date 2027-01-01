#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <dnx/chart.h>
#include <dnx/theme.h>

namespace dnx {
enum class OverwritePolicy { Reject, Prompt, Allow };

struct ImportedEntry {
  std::string name;
  std::string id;
};

struct OverwriteCandidate {
  std::string sourcePath;
  std::string sourceName;
  std::string id;
  std::string name;
  bool isPackage = false;
  int installedVersion = 0;
  int incomingVersion = 0;
};

struct ImportOutcome {
  std::vector<ImportedEntry> imported;
  std::vector<OverwriteCandidate> overwrites;
  std::vector<PackageError> errors;
  bool libraryReloadRequired = false;
};

// Installs ZIP archives holding a music package (package.json) or a standalone
// song (song.json) beneath directory. Every archive is extracted and validated
// in staging before it becomes visible to the resource system.
ImportOutcome
importMusicArchives(Library &library, std::span<const std::string> sources,
                    const std::filesystem::path &directory,
                    OverwritePolicy overwrite = OverwritePolicy::Reject);
// Installs ZIP archives holding a theme (theme.json) beneath directory.
ImportOutcome importThemeArchives(ThemeCatalog &themes,
                                  std::span<const std::string> sources,
                                  const std::filesystem::path &directory);
} // namespace dnx
