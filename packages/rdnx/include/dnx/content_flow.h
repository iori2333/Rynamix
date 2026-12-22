#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include <dnx/chart.h>
#include <dnx/package_import.h>
#include <dnx/resources.h>
#include <dnx/task.h>
#include <dnx/theme.h>

struct SDL_Window;

namespace dnx {
struct AppState;

enum class ContentKind { Music, Song, Theme };

struct ContentNotice {
  std::string title;
  std::string message;
};

struct ContentUpdate {
  std::optional<ContentNotice> notice;
  bool importStarted = false;
  bool importFinished = false;
  bool musicChanged = false;
  bool themesChanged = false;
  bool musicReset = false;
};

// Drives system picker imports and removes externally supplied content.
class ContentFlow {
public:
  void configure(std::filesystem::path musicPackagesDirectory,
                 std::filesystem::path themesDirectory,
                 ResourceId libraryIndex);
  const std::filesystem::path &musicPackagesDirectory() const {
    return musicPackagesDirectory_;
  }
  const std::filesystem::path &themesDirectory() const {
    return themesDirectory_;
  }
  const ResourceId &libraryIndex() const { return libraryIndex_; }
  bool openImport(ContentKind kind, SDL_Window *window, std::string &error);
  bool pending() const { return pending_.has_value() || importTask_.valid(); }
  bool importing() const { return importTask_.valid(); }
  void shutdown() { importTask_.reset(); }
  ContentUpdate pollImport(AppState &state);

  bool isDeletable(const AppState &state, ContentKind kind,
                   std::string_view id) const;
  ContentNotice deletePrompt(const AppState &state, ContentKind kind,
                             std::string_view id) const;
  ContentUpdate remove(AppState &state, ContentKind kind,
                       std::string_view id) const;

private:
  struct ImportJobResult {
    ContentKind kind;
    ImportOutcome outcome;
    std::optional<Library> library;
    std::optional<ThemeCatalog> themes;
  };

  std::filesystem::path musicPackagesDirectory_;
  std::filesystem::path themesDirectory_;
  ResourceId libraryIndex_;
  std::optional<ContentKind> pending_;
  Task<ImportJobResult> importTask_;
};
} // namespace dnx
