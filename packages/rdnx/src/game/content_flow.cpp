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

std::string formatOverwriteList(std::span<const OverwriteCandidate> items) {
  std::string list;
  for (const auto &item : items) {
    list += "  ";
    list += item.name.empty() ? item.id : item.name;
    list += " (v";
    list += std::to_string(item.installedVersion);
    if (item.installedVersion != item.incomingVersion) {
      list += " -> v";
      list += std::to_string(item.incomingVersion);
    }
    list += ")\n";
  }
  return list;
}

void cleanupPendingFiles(const std::vector<OverwriteCandidate> &candidates) {
  std::vector<std::string> paths;
  paths.reserve(candidates.size());
  for (const auto &candidate : candidates) {
    paths.push_back(candidate.sourcePath);
  }
  platform::cleanupFilePickerFiles(paths);
}

ContentNotice makeOutcomeNotice(const ImportOutcome &outcome, const Texts &tr) {
  const auto title = outcome.errors.empty()     ? tr(TextId::ImportSuccess)
                     : outcome.imported.empty() ? tr(TextId::ImportFailed)
                                                : tr(TextId::ImportPartial);
  return ContentNotice{title, formatOutcome(outcome, tr)};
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

void ContentFlow::shutdown() {
  importTask_.reset();
  if (pendingOverwrite_) {
    cleanupPendingFiles(pendingOverwrite_->candidates);
    pendingOverwrite_.reset();
  }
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

bool ContentFlow::startMusicImport(const AppState &state,
                                   std::vector<std::string> files) {
  if (pending() || files.empty()) {
    return false;
  }
  Library library = state.library;
  auto directory = musicPackagesDirectory_;
  importTask_.start([files = std::move(files), library = std::move(library),
                     directory = std::move(directory)]() mutable {
    auto outcome =
        importMusicArchives(library, files, directory, OverwritePolicy::Prompt);
    // Clean up completed files immediately; retain only files awaiting
    // overwrite confirmation.
    std::vector<std::string> doneFiles;
    doneFiles.reserve(files.size());
    for (const auto &path : files) {
      const bool retained = std::ranges::any_of(
          outcome.overwrites,
          [&](const OverwriteCandidate &c) { return c.sourcePath == path; });
      if (!retained) {
        doneFiles.push_back(path);
      }
    }
    platform::cleanupFilePickerFiles(doneFiles);
    return ImportJobResult{ContentKind::Music, std::move(outcome),
                           std::move(library), std::nullopt, false};
  });
  return true;
}

ContentUpdate ContentFlow::confirmOverwrite(const AppState &state) {
  ContentUpdate update;
  if (!pendingOverwrite_ || importTask_.valid()) {
    return update;
  }
  auto pending = std::exchange(pendingOverwrite_, std::nullopt);
  std::vector<std::string> files;
  files.reserve(pending->candidates.size());
  for (const auto &candidate : pending->candidates) {
    files.push_back(candidate.sourcePath);
  }
  Library library = state.library;
  auto directory = musicPackagesDirectory_;
  auto index = libraryIndex_;
  importTask_.start([files = std::move(files), library = std::move(library),
                     directory = std::move(directory), index = std::move(index),
                     priorImported = std::move(pending->priorImported),
                     priorErrors = std::move(pending->priorErrors)]() mutable {
    struct Cleanup {
      const std::vector<std::string> &paths;
      ~Cleanup() { platform::cleanupFilePickerFiles(paths); }
    } cleanup{files};
    auto outcome =
        importMusicArchives(library, files, directory, OverwritePolicy::Allow);
    if (outcome.libraryReloadRequired) {
      auto reloaded = loadStartupContent(index, directory);
      library = std::move(reloaded.library);
    }
    // Prepend any non-conflicting results from pass 1.
    if (!priorImported.empty()) {
      priorImported.insert(priorImported.end(),
                           std::make_move_iterator(outcome.imported.begin()),
                           std::make_move_iterator(outcome.imported.end()));
      outcome.imported = std::move(priorImported);
    }
    if (!priorErrors.empty()) {
      priorErrors.insert(priorErrors.end(),
                         std::make_move_iterator(outcome.errors.begin()),
                         std::make_move_iterator(outcome.errors.end()));
      outcome.errors = std::move(priorErrors);
    }
    return ImportJobResult{ContentKind::Music, std::move(outcome),
                           std::move(library), std::nullopt, true};
  });
  update.importStarted = true;
  return update;
}

ContentUpdate ContentFlow::cancelOverwrite(const AppState &state) {
  ContentUpdate update;
  if (!pendingOverwrite_) {
    return update;
  }
  auto pending = std::exchange(pendingOverwrite_, std::nullopt);
  cleanupPendingFiles(pending->candidates);
  if (!pending->priorImported.empty() || !pending->priorErrors.empty()) {
    ImportOutcome merged;
    merged.imported = std::move(pending->priorImported);
    merged.errors = std::move(pending->priorErrors);
    update.notice = makeOutcomeNotice(merged, state.settings.texts());
  }
  return update;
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
        update.notice = makeOutcomeNotice(job.outcome, tr);
      } else {
        if (!job.outcome.imported.empty() && job.library) {
          state.library = std::move(*job.library);
          update.musicChanged = true;
          update.musicReset =
              job.overwritePass && job.outcome.libraryReloadRequired;
        }
        if (!job.outcome.overwrites.empty()) {
          pendingOverwrite_ = PendingOverwrite{
              std::move(job.outcome.overwrites),
              std::move(job.outcome.imported),
              std::move(job.outcome.errors),
          };
          update.overwriteConfirm = ContentNotice{
              tr(TextId::ConfirmOverwrite),
              tr.format(TextId::OverwriteMusicPrompt,
                        formatOverwriteList(pendingOverwrite_->candidates))};
        } else {
          update.notice = makeOutcomeNotice(job.outcome, tr);
        }
      }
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
                             std::nullopt, std::move(themes), false};
    });
  } else {
    startMusicImport(state, std::move(files));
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
