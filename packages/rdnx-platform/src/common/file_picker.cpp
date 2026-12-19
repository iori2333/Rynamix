#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_dialog.h>

#include <dnx/platform.h>
#include "platform_internal.h"

namespace dnx::platform {
namespace {
struct ZipPickerState {
  std::mutex mutex;
  bool pending = false;
  std::uint64_t nextId = 1;
  std::uint64_t activeId = 0;
  std::optional<FilePickerResult> result;
};

ZipPickerState &zipPickerState() {
  static ZipPickerState state;
  return state;
}

void storeResult(std::optional<std::uint64_t> expected,
                 FilePickerResult result) {
  auto &state = zipPickerState();
  std::lock_guard lock(state.mutex);
  if (!state.pending || (expected && state.activeId != expected.value())) {
    return;
  }
  state.pending = false;
  state.result = std::move(result);
}

#ifndef SDL_PLATFORM_OPENHARMONY
void SDLCALL zipDialogCallback(void *, const char *const *filelist, int) {
  FilePickerResult result;
  if (!filelist) {
    result.error = SDL_GetError();
  } else {
    for (auto *const *file = filelist; *file; ++file) {
      result.files.emplace_back(*file);
    }
    result.cancelled = result.files.empty();
  }
  storeResult(std::nullopt, std::move(result));
}
#endif
} // namespace

bool openZipFilePicker(SDL_Window *window, std::string *error) {
  auto &state = zipPickerState();
  [[maybe_unused]] std::uint64_t requestId = 0;

  {
    std::lock_guard lock(state.mutex);
    if (state.pending) {
      if (error) {
        *error = "A file picker is already open";
      }
      return false;
    }
    state.pending = true;
    state.activeId = state.nextId++;
    requestId = state.activeId;
  }

#ifdef SDL_PLATFORM_OPENHARMONY
  std::string launchError;
  if (!startHarmonyZipPicker(requestId, launchError)) {
    std::lock_guard lock(state.mutex);
    if (state.activeId == requestId) {
      state.pending = false;
    }
    if (error) {
      *error =
          launchError.empty() ? "Cannot open the file picker" : launchError;
    }
    return false;
  }
#else
  static constexpr SDL_DialogFileFilter filters[] = {{"ZIP archive", "zip"}};
  SDL_ShowOpenFileDialog(zipDialogCallback, nullptr, window, filters, 1,
                         nullptr, true);
#endif
  return true;
}

std::optional<FilePickerResult> takeFilePickerResult() {
  auto &state = zipPickerState();
  std::lock_guard lock(state.mutex);
  if (!state.result) {
    return std::nullopt;
  }
  return std::exchange(state.result, std::nullopt);
}

void cleanupFilePickerFiles(
    [[maybe_unused]] std::span<const std::string> files) {
#ifdef SDL_PLATFORM_OPENHARMONY
  cleanupHarmonyZipPickerFiles(files);
#endif
}

#ifdef SDL_PLATFORM_OPENHARMONY
void deliverHarmonyZipPickerResult(std::uint64_t requestId,
                                   std::vector<std::string> files,
                                   std::string error) {
  FilePickerResult result;
  result.files = std::move(files);
  result.error = std::move(error);
  result.cancelled = result.error.empty() && result.files.empty();
  storeResult(requestId, std::move(result));
}
#endif
} // namespace dnx::platform
