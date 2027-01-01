#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

#include <dnx/json.h>
#include <dnx/music_package.h>
#include <dnx/package_import.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/resources.h>

namespace dnx {
namespace {
std::optional<std::filesystem::path>
findMusicSource(const std::filesystem::path &directory, std::string_view id) {
  try {
    for (const auto &source : platform::discoverMusicPackages(directory)) {
      if (platform::packageId(source) == id) {
        return source;
      }
    }
  } catch (const std::exception &) {
  }
  return std::nullopt;
}

void eraseExternalPackage(Library &library, std::string_view id) {
  const auto it = std::ranges::find(library.packages, id, &MusicPackage::id);
  if (it == library.packages.end()) {
    return;
  }
  const auto index =
      static_cast<std::size_t>(std::distance(library.packages.begin(), it));
  std::erase_if(library.songs, [&](const SongEntry &song) {
    return song.packageIndex && *song.packageIndex == index;
  });
  for (auto &song : library.songs) {
    if (song.packageIndex && *song.packageIndex > index) {
      --(*song.packageIndex);
    }
  }
  std::erase_if(library.ranks, [&](const RankEntry &rank) {
    return rank.packageIndex == index;
  });
  for (auto &rank : library.ranks) {
    if (rank.packageIndex > index) {
      --rank.packageIndex;
    }
  }
  library.packages.erase(it);
}

void eraseStandaloneSong(Library &library, std::string_view id) {
  std::erase_if(library.songs, [&](const SongEntry &song) {
    return !song.packageIndex && song.id == id;
  });
}

std::string percentDecode(std::string_view text) {
  std::string result;
  result.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    const auto hex = [](char c) -> int {
      if (c >= '0' && c <= '9') {
        return c - '0';
      }
      if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
      }
      if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
      }
      return -1;
    };
    if (text[i] == '%' && i + 2 < text.size()) {
      const int high = hex(text[i + 1]);
      const int low = hex(text[i + 2]);
      if (high >= 0 && low >= 0) {
        result.push_back(static_cast<char>(high * 16 + low));
        i += 2;
        continue;
      }
    }
    result.push_back(text[i]);
  }
  return result;
}

std::string sourceName(const std::string &source) {
  if (source.starts_with("content://")) {
    std::string tail = percentDecode(source);
    const auto slash = tail.find_last_of('/');
    if (slash != std::string::npos) {
      tail.erase(0, slash + 1);
    }
    const auto colon = tail.find_last_of(':');
    if (colon != std::string::npos) {
      tail.erase(0, colon + 1);
    }
    return tail.empty() ? source : tail;
  }
  return pathToUtf8(std::filesystem::path(pathFromUtf8(source)).filename());
}

bool hasZipExtension(const std::string &source) {
  if (source.starts_with("content://")) {
    // Android document providers may not expose a file extension.
    return true;
  }
  std::string extension =
      pathToUtf8(std::filesystem::path(pathFromUtf8(source)).extension());
  std::ranges::transform(extension, extension.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return extension == ".zip";
}

bool isWindowsReservedName(std::string_view name) {
  const auto dot = name.find('.');
  const auto stem = dot == std::string_view::npos ? name : name.substr(0, dot);
  std::string upper(stem);
  std::ranges::transform(upper, upper.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });
  if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL") {
    return true;
  }
  if (upper.size() == 4 &&
      (upper.starts_with("COM") || upper.starts_with("LPT")) &&
      upper[3] >= '1' && upper[3] <= '9') {
    return true;
  }
  return false;
}

bool isReservedMusicNamespace(std::string_view name) {
  if (name.starts_with('.')) {
    return true;
  }
  std::string lower(name);
  std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return lower == "packages" || lower == "themes" || lower == "tutorial" ||
         lower.starts_with("__rdnx_");
}

bool safeDirectoryName(std::string_view name) {
  if (name.empty() || name == "." || name == ".." || name.back() == '.' ||
      name.back() == ' ' || isWindowsReservedName(name)) {
    return false;
  }
  for (const unsigned char c : name) {
    if (c < 0x20 || c == 0x7f) {
      return false;
    }
    switch (c) {
    case '/':
    case '\\':
    case ':':
    case '*':
    case '?':
    case '"':
    case '<':
    case '>':
    case '|':
      return false;
    default:
      break;
    }
  }
  return true;
}

nlohmann::json readJsonFile(const std::filesystem::path &file) {
  std::ifstream stream(file, std::ios::binary);
  if (!stream) {
    throw std::runtime_error("Cannot read " + pathToUtf8(file.filename()));
  }
  return nlohmann::json::parse(stream);
}

std::string uniqueDirectoryName(const std::filesystem::path &directory,
                                const std::string &preferred) {
  const std::string base =
      safeDirectoryName(preferred) && !isReservedMusicNamespace(preferred)
          ? preferred
          : "song";
  const auto available = [&](const std::string &candidate) {
    return !isReservedMusicNamespace(candidate) &&
           !std::filesystem::exists(directory / pathFromUtf8(candidate)) &&
           !std::filesystem::exists(directory /
                                    pathFromUtf8(candidate + ".zip"));
  };
  std::string name = base;
  for (int suffix = 2; !available(name); ++suffix) {
    name = base + "-" + std::to_string(suffix);
  }
  return name;
}

class StagingDirectory {
public:
  explicit StagingDirectory(const std::filesystem::path &parent) {
    std::error_code error;
    std::filesystem::create_directories(parent, error);
    if (error) {
      throw std::runtime_error("Cannot create package directory: " +
                               error.message());
    }
    static std::atomic<std::uint64_t> sequence{};
    const auto stamp =
        std::chrono::steady_clock::now().time_since_epoch().count();
    for (int attempt = 0; attempt < 64; ++attempt) {
      const auto name = std::format(".import-{}-{}-{}", stamp,
                                    sequence.fetch_add(1), attempt);
      const auto candidate = parent / pathFromUtf8(name);
      if (std::filesystem::create_directory(candidate, error)) {
        path_ = candidate;
        return;
      }
      if (!error) {
        throw std::runtime_error("Cannot create import staging directory");
      }
    }
    throw std::runtime_error("Cannot create import staging directory");
  }

  ~StagingDirectory() {
    if (!path_.empty()) {
      std::error_code error;
      std::filesystem::remove_all(path_, error);
    }
  }

  StagingDirectory(const StagingDirectory &) = delete;
  StagingDirectory &operator=(const StagingDirectory &) = delete;
  const std::filesystem::path &path() const { return path_; }

private:
  std::filesystem::path path_;
};

void extract(const std::string &source, const std::filesystem::path &content) {
  std::error_code error;
  std::filesystem::create_directory(content, error);
  if (error) {
    throw std::runtime_error("Cannot create archive staging directory: " +
                             error.message());
  }
  resources().extractArchive(source, content);
}

} // namespace

ImportOutcome importMusicArchives(Library &library,
                                  std::span<const std::string> sources,
                                  const std::filesystem::path &directory,
                                  OverwritePolicy overwrite) {
  ImportOutcome outcome;
  for (const auto &source : sources) {
    const auto name = sourceName(source);
    try {
      if (!hasZipExtension(source)) {
        throw std::invalid_argument("Only .zip archives can be imported");
      }
      StagingDirectory staging(directory);
      const auto content = staging.path() / "content";
      extract(source, content);

      const bool hasPackage =
          std::filesystem::is_regular_file(content / "package.json");
      const bool hasSong =
          std::filesystem::is_regular_file(content / "song.json");
      const bool hasTheme =
          std::filesystem::is_regular_file(content / "theme.json");
      if (hasPackage && hasSong) {
        throw std::invalid_argument(
            "Archive root contains both package.json and song.json");
      }
      if (!hasPackage && !hasSong) {
        if (hasTheme) {
          throw std::invalid_argument(
              "This is a theme archive, not a music package or song");
        }
        throw std::invalid_argument(
            "Archive root has no package.json or song.json");
      }

      const auto manifestFile =
          content / (hasPackage ? "package.json" : "song.json");
      const auto manifest = readJsonFile(manifestFile);
      if (!manifest.is_object()) {
        throw std::invalid_argument("Manifest must be a JSON object");
      }
      const auto id = manifest.at("id").get<std::string>();
      const bool hasControl = std::ranges::any_of(
          id, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
      if (id.empty() || hasControl || id.find('\0') != std::string::npos) {
        throw std::invalid_argument(hasPackage ? "Invalid package ID"
                                               : "Invalid song ID");
      }
      if (hasPackage &&
          (!safeDirectoryName(id) || isReservedMusicNamespace(id))) {
        throw std::invalid_argument("Invalid package ID: " + id);
      }

      const auto &versionField = manifest.at("version");
      if (!versionField.is_number_integer() || versionField.get<int>() < 1) {
        throw std::invalid_argument(hasPackage ? "Invalid package version"
                                               : "Invalid song version");
      }
      const int incomingVersion = versionField.get<int>();
      const std::string displayTitle =
          manifest.contains("name") && manifest.at("name").is_string() &&
                  !manifest.at("name").get_ref<const std::string &>().empty()
              ? manifest.at("name").get<std::string>()
              : id;

      bool existingInstalled = false;
      int installedVersion = 0;
      std::string existingMountId;
      if (hasPackage) {
        const auto it =
            std::ranges::find(library.packages, id, &MusicPackage::id);
        if (it != library.packages.end()) {
          if (it->builtIn) {
            throw std::runtime_error(
                "Built-in music package cannot be overwritten: " + id);
          }
          existingInstalled = true;
          installedVersion = it->version;
          existingMountId = it->id;
        } else if (std::filesystem::exists(directory / pathFromUtf8(id)) ||
                   std::filesystem::exists(directory /
                                           pathFromUtf8(id + ".zip"))) {
          throw std::runtime_error("Music package already installed: " + id);
        }
      } else {
        const auto it =
            std::ranges::find_if(library.songs, [&](const SongEntry &song) {
              return !song.packageIndex && song.id == id;
            });
        if (it != library.songs.end()) {
          existingInstalled = true;
          installedVersion = it->version;
          existingMountId = it->resourceRoot.path();
        }
      }

      if (existingInstalled) {
        if (incomingVersion < installedVersion) {
          throw std::runtime_error(
              std::format("Installed version (v{}) is newer than archive "
                          "version (v{})",
                          installedVersion, incomingVersion));
        }
        if (overwrite == OverwritePolicy::Reject) {
          throw std::runtime_error(
              (hasPackage ? "Music package already installed: "
                          : "Standalone song already installed: ") +
              id);
        }
        if (overwrite == OverwritePolicy::Prompt &&
            std::ranges::any_of(
                outcome.overwrites, [&](const OverwriteCandidate &item) {
                  return item.isPackage == hasPackage && item.id == id;
                })) {
          throw std::runtime_error("Duplicate archive in selection: " + id);
        }
      }

      std::string folder;
      if (hasPackage) {
        folder = id;
      } else if (existingInstalled && safeDirectoryName(existingMountId) &&
                 !isReservedMusicNamespace(existingMountId)) {
        folder = existingMountId;
      } else {
        folder = uniqueDirectoryName(directory, id);
      }

      const auto staged = staging.path() / pathFromUtf8(folder);
      std::filesystem::rename(content, staged);

      Library candidate = library;
      if (existingInstalled) {
        if (hasPackage) {
          eraseExternalPackage(candidate, id);
        } else {
          eraseStandaloneSong(candidate, id);
        }
      }
      const std::array<std::filesystem::path, 1> stagedSources{staged};
      std::vector<PackageError> errors;
      loadMusicPackages(candidate, stagedSources, &errors);
      if (!errors.empty()) {
        throw std::invalid_argument(errors.front().reason);
      }
      resources().unmount(staged);

      if (existingInstalled && overwrite == OverwritePolicy::Prompt) {
        outcome.overwrites.push_back({source, name, id, displayTitle,
                                      hasPackage, installedVersion,
                                      incomingVersion});
        continue;
      }

      const auto destination = directory / pathFromUtf8(folder);
      if (existingInstalled) {
        const auto existingSource = findMusicSource(directory, existingMountId);
        if (!existingSource) {
          throw std::runtime_error("Installed source files were not found: " +
                                   existingMountId);
        }
        const auto backup = staging.path() / "backup";
        resources().unmount(*existingSource);
        try {
          std::filesystem::rename(*existingSource, backup);
        } catch (...) {
          try {
            resources().mount(*existingSource, ResourceId(existingMountId));
          } catch (...) {
          }
          throw;
        }
        try {
          std::filesystem::rename(staged, destination);
          resources().mount(destination, ResourceId(folder));
        } catch (...) {
          std::error_code ignored;
          std::filesystem::remove_all(destination, ignored);
          std::filesystem::rename(backup, *existingSource, ignored);
          try {
            resources().mount(*existingSource, ResourceId(existingMountId));
          } catch (...) {
          }
          throw;
        }
        outcome.libraryReloadRequired = true;
      } else {
        std::filesystem::rename(staged, destination);
        try {
          resources().mount(destination, ResourceId(folder));
        } catch (...) {
          std::error_code ignored;
          std::filesystem::remove_all(destination, ignored);
          throw;
        }
      }
      library = std::move(candidate);
      outcome.imported.push_back({name, id});
    } catch (const std::exception &error) {
      outcome.errors.push_back({name, error.what()});
    }
  }
  return outcome;
}

ImportOutcome importThemeArchives(ThemeCatalog &themes,
                                  std::span<const std::string> sources,
                                  const std::filesystem::path &directory) {
  ImportOutcome outcome;
  for (const auto &source : sources) {
    const auto name = sourceName(source);
    try {
      if (!hasZipExtension(source)) {
        throw std::invalid_argument("Only .zip archives can be imported");
      }
      StagingDirectory staging(directory);
      const auto content = staging.path() / "content";
      extract(source, content);

      if (!std::filesystem::is_regular_file(content / "theme.json")) {
        if (std::filesystem::is_regular_file(content / "package.json") ||
            std::filesystem::is_regular_file(content / "song.json")) {
          throw std::invalid_argument(
              "This is a music archive, not a theme archive");
        }
        throw std::invalid_argument("Archive root has no theme.json");
      }

      const auto manifest = readJsonFile(content / "theme.json");
      if (!manifest.is_object()) {
        throw std::invalid_argument("Manifest must be a JSON object");
      }
      const auto id = manifest.at("id").get<std::string>();
      if (!safeDirectoryName(id) || id.starts_with('.') ||
          id == defaultThemeId) {
        throw std::invalid_argument("Invalid theme ID: " + id);
      }
      if (std::ranges::any_of(themes.entries, [&](const auto &theme) {
            return theme.id == id;
          })) {
        throw std::runtime_error("Theme already installed: " + id);
      }
      if (std::filesystem::exists(directory / pathFromUtf8(id))) {
        throw std::runtime_error("Theme already installed: " + id);
      }

      const auto staged = staging.path() / pathFromUtf8(id);
      std::filesystem::rename(content, staged);
      (void)loadExternalTheme(staged, themes.entries.front());
      resources().unmount(staged);

      const auto destination = directory / pathFromUtf8(id);
      std::filesystem::rename(staged, destination);
      Theme theme;
      try {
        theme = loadExternalTheme(destination, themes.entries.front());
      } catch (...) {
        std::error_code ignored;
        std::filesystem::remove_all(destination, ignored);
        throw;
      }
      themes.entries.push_back(std::move(theme));
      outcome.imported.push_back({name, id});
    } catch (const std::exception &error) {
      outcome.errors.push_back({name, error.what()});
    }
  }
  return outcome;
}
} // namespace dnx
