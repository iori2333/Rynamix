#include <algorithm>
#include <stdexcept>
#include <utility>

#include <dnx/app_state.h>
#include <dnx/content_flow.h>
#include <dnx/package_import.h>
#include <dnx/platform.h>
#include <dnx/stage_startup.h>
#include <dnx/theme.h>

namespace dnx {
namespace {
std::string formatOutcome(const ImportOutcome &outcome, const Texts &tr) {
  std::string message;
  if (!outcome.imported.empty()) {
    message += tr(TextId::ImportedItems);
    message += ":\n";
    for (const auto &entry : outcome.imported) {
      message += "  ";
      message += entry.name;
      if (!entry.id.empty() && entry.name != entry.id) {
        message += " (";
        message += entry.id;
        message += ")";
      }
      message += "\n";
    }
  }
  if (!outcome.errors.empty()) {
    if (!message.empty()) {
      message += "\n";
    }
    message += tr(TextId::FailedItems);
    message += ":\n";
    for (const auto &failure : outcome.errors) {
      message += "  ";
      message += failure.source;
      if (!failure.reason.empty()) {
        message += ": ";
        message += failure.reason;
      }
      message += "\n";
    }
  }
  return message;
}

std::optional<std::filesystem::path>
findSource(const std::filesystem::path &directory, const std::string &id,
           ContentKind kind) {
  std::vector<std::filesystem::path> sources;
  try {
    sources = kind == ContentKind::Theme
                  ? platform::discoverThemes(directory)
                  : platform::discoverMusicPackages(directory);
  } catch (const std::exception &) {
    return std::nullopt;
  }
  for (const auto &source : sources) {
    if (platform::packageId(source) == id) {
      return source;
    }
  }
  return std::nullopt;
}

std::string displayName(const AppState &state, ContentKind kind,
                        std::string_view id) {
  if (kind == ContentKind::Music) {
    const auto it =
        std::ranges::find(state.library.packages, id, &MusicPackage::id);
    if (it != state.library.packages.end() && !it->name.empty()) {
      return it->name;
    }
  } else if (kind == ContentKind::Song) {
    const auto it =
        std::ranges::find_if(state.library.songs, [&](const auto &s) {
          return !s.packageIndex && s.resourceRoot.path() == id;
        });
    if (it != state.library.songs.end()) {
      return !it->name.empty() ? it->name : it->id;
    }
  } else {
    const auto it = std::ranges::find(state.themes.entries, id, &Theme::id);
    if (it != state.themes.entries.end() && !it->name.empty()) {
      return it->name;
    }
  }
  return std::string(id);
}
} // namespace

void ContentFlow::configure(std::filesystem::path musicPackagesDirectory,
                            std::filesystem::path themesDirectory,
                            ResourceId libraryIndex) {
  musicPackagesDirectory_ = std::move(musicPackagesDirectory);
  themesDirectory_ = std::move(themesDirectory);
  libraryIndex_ = std::move(libraryIndex);
}

bool ContentFlow::openImport(ContentKind kind, SDL_Window *window,
                             std::string &error) {
  if (pending()) {
    error = "An import is already in progress";
    return false;
  }
  if (!platform::openZipFilePicker(window, &error)) {
    return false;
  }
  pending_ = kind;
  return true;
}

ContentUpdate ContentFlow::pollImport(AppState &state) {
  ContentUpdate update;
  if (importTask_.valid()) {
    if (!importTask_.ready()) {
      return update;
    }
    const Texts tr = state.settings.texts();
    update.importFinished = true;
    try {
      auto job = importTask_.get();
      if (job.kind == ContentKind::Theme) {
        if (!job.outcome.imported.empty() && job.themes) {
          state.themes = std::move(*job.themes);
          update.themesChanged = true;
        }
      } else {
        if (!job.outcome.imported.empty() && job.library) {
          state.library = std::move(*job.library);
          update.musicChanged = true;
        }
      }
      const auto title = job.outcome.errors.empty() ? tr(TextId::ImportSuccess)
                         : job.outcome.imported.empty()
                             ? tr(TextId::ImportFailed)
                             : tr(TextId::ImportPartial);
      update.notice = ContentNotice{title, formatOutcome(job.outcome, tr)};
    } catch (const std::exception &error) {
      update.notice = ContentNotice{tr(TextId::ImportFailed), error.what()};
    }
    return update;
  }

  auto result = platform::takeFilePickerResult();
  if (!result) {
    return update;
  }
  const auto kind = std::exchange(pending_, std::nullopt);
  if (!kind) {
    platform::cleanupFilePickerFiles(result->files);
    return update;
  }

  const Texts tr = state.settings.texts();
  if (!result->error.empty()) {
    platform::cleanupFilePickerFiles(result->files);
    update.notice = ContentNotice{tr(TextId::ImportFailed), result->error};
    return update;
  }
  if (result->cancelled || result->files.empty()) {
    platform::cleanupFilePickerFiles(result->files);
    return update;
  }

  auto files = std::move(result->files);
  if (*kind == ContentKind::Theme) {
    ThemeCatalog themes = state.themes;
    auto directory = themesDirectory_;
    importTask_.start([files = std::move(files), themes = std::move(themes),
                       directory = std::move(directory)]() mutable {
      struct Cleanup {
        const std::vector<std::string> &paths;
        ~Cleanup() { platform::cleanupFilePickerFiles(paths); }
      } cleanup{files};
      auto outcome = importThemeArchives(themes, files, directory);
      return ImportJobResult{ContentKind::Theme, std::move(outcome),
                             std::nullopt, std::move(themes)};
    });
  } else {
    Library library = state.library;
    auto directory = musicPackagesDirectory_;
    importTask_.start([files = std::move(files), library = std::move(library),
                       directory = std::move(directory)]() mutable {
      struct Cleanup {
        const std::vector<std::string> &paths;
        ~Cleanup() { platform::cleanupFilePickerFiles(paths); }
      } cleanup{files};
      auto outcome = importMusicArchives(library, files, directory);
      return ImportJobResult{ContentKind::Music, std::move(outcome),
                             std::move(library), std::nullopt};
    });
  }

  update.importStarted = true;
  return update;
}

bool ContentFlow::isDeletable(const AppState &state, ContentKind kind,
                              std::string_view id) const {
  if (kind == ContentKind::Music) {
    const auto it =
        std::ranges::find(state.library.packages, id, &MusicPackage::id);
    return it != state.library.packages.end() && !it->builtIn;
  }
  if (kind == ContentKind::Song) {
    return std::ranges::any_of(state.library.songs, [&](const auto &song) {
      return !song.packageIndex && song.resourceRoot.path() == id;
    });
  }
  if (id == defaultThemeId) {
    return false;
  }
  return std::ranges::find(state.themes.entries, id, &Theme::id) !=
         state.themes.entries.end();
}

ContentNotice ContentFlow::deletePrompt(const AppState &state, ContentKind kind,
                                        std::string_view id) const {
  const auto tr = state.settings.texts();
  const auto name = displayName(state, kind, id);
  const auto promptId = kind == ContentKind::Music ? TextId::DeletePackagePrompt
                        : kind == ContentKind::Song ? TextId::DeleteSongPrompt
                                                    : TextId::DeleteThemePrompt;
  return ContentNotice{tr(TextId::ConfirmDelete), tr.format(promptId, name)};
}

ContentUpdate ContentFlow::remove(AppState &state, ContentKind kind,
                                  std::string_view id) const {
  ContentUpdate update;
  const auto tr = state.settings.texts();
  const auto &directory =
      kind == ContentKind::Theme ? themesDirectory_ : musicPackagesDirectory_;
  std::optional<std::filesystem::path> unmounted;
  try {
    if (!isDeletable(state, kind, id)) {
      throw std::invalid_argument("Content is not removable");
    }
    const auto source = findSource(directory, std::string(id), kind);
    if (!source) {
      throw std::runtime_error("Source files were not found");
    }
    if (kind != ContentKind::Theme) {
      state.audio.clearCache();
    }
    resources().unmount(*source);
    unmounted = source;
    std::error_code error;
    std::filesystem::remove_all(*source, error);
    if (error) {
      throw std::runtime_error(error.message());
    }
    unmounted.reset();

    if (kind != ContentKind::Theme) {
      auto content = loadStartupContent(libraryIndex_, musicPackagesDirectory_);
      state.library = std::move(content.library);
      update.musicChanged = true;
      update.musicReset = true;
    } else {
      state.themes = loadThemes(themesDirectory_);
      update.themesChanged = true;
    }
  } catch (const std::exception &error) {
    if (unmounted) {
      const auto root = kind == ContentKind::Theme
                            ? ResourceId("themes") / std::string(id)
                            : ResourceId(std::string(id));
      resources().mount(*unmounted, root);
    }
    update.notice = ContentNotice{tr(TextId::DeleteFailed), error.what()};
  }
  return update;
}
} // namespace dnx
