#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "platform_internal.h"
#include <algorithm>
#include <initializer_list>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>

namespace dnx::platform {
namespace {
SDL_AssertState SDLCALL reportAssertion(const SDL_AssertData *data, void *) {
  SDL_LogCritical(SDL_LOG_CATEGORY_ASSERT, "SDL assertion failed: %s (%s:%d)",
                  data->condition, data->filename, data->linenum);
  return SDL_ASSERTION_ABORT;
}
} // namespace

void initialize() {
  initializeNativeProcess();
  SDL_SetAssertionHandler(reportAssertion, nullptr);
}

std::filesystem::path desktopMusicPackagesDirectory() {
  const auto directory = pathFromUtf8(DNX_MUSIC_PACKAGES_DIR);
  return directory.is_absolute() ? directory
                                 : pathFromUtf8(SDL_GetBasePath()) / directory;
}
std::filesystem::path themesDirectory() {
#if defined(SDL_PLATFORM_ANDROID) || defined(SDL_PLATFORM_OPENHARMONY)
  return settingsFile().parent_path() / "themes";
#else
  const auto directory = pathFromUtf8(DNX_THEMES_DIR);
  return directory.is_absolute() ? directory
                                 : pathFromUtf8(SDL_GetBasePath()) / directory;
#endif
}
std::string packageId(const std::filesystem::path &source) {
  return pathToUtf8(std::filesystem::is_directory(source) ? source.filename()
                                                          : source.stem());
}
static std::vector<std::filesystem::path>
discoverPackages(const std::filesystem::path &directory,
                 std::initializer_list<const char *> manifests) {
  std::filesystem::create_directories(directory);
  std::map<std::string, std::filesystem::path> selected;
  for (const auto &entry : std::filesystem::directory_iterator(directory)) {
    if (entry.is_directory()) {
      if (std::ranges::any_of(manifests, [&](const char *name) {
            return std::filesystem::is_regular_file(entry.path() / name);
          })) {
        selected.insert_or_assign(pathToUtf8(entry.path().filename()),
                                  entry.path());
      }
    } else if (entry.is_regular_file() &&
               SDL_strcasecmp(pathToUtf8(entry.path().extension()).c_str(),
                              ".zip") == 0 &&
               !std::filesystem::is_directory(directory /
                                              entry.path().stem())) {
      selected.try_emplace(pathToUtf8(entry.path().stem()), entry.path());
    }
  }
  std::vector<std::filesystem::path> sources;
  for (const auto &[id, source] : selected) {
    sources.push_back(source);
  }
  return sources;
}
std::vector<std::filesystem::path>
discoverMusicPackages(const std::filesystem::path &directory) {
  return discoverPackages(directory, {"package.json", "song.json"});
}
std::vector<std::filesystem::path>
discoverThemes(const std::filesystem::path &directory) {
  return discoverPackages(directory, {"theme.json"});
}

std::filesystem::path desktopResourceSource() {
  const auto source = pathFromUtf8(DNX_RESOURCE_SOURCE);
  return source.is_absolute() ? source
                              : pathFromUtf8(SDL_GetBasePath()) / source;
}

std::filesystem::path settingsFile() {
  const std::unique_ptr<char, decltype(&SDL_free)> directory(
      SDL_GetPrefPath(nullptr, "rynamix"), SDL_free);
  if (!directory) {
    throw std::runtime_error(SDL_GetError());
  }
  return pathFromUtf8(directory.get()) / "settings.json";
}
FileBytes readFile(const std::filesystem::path &file) {
  std::size_t size = 0;
  const std::unique_ptr<void, decltype(&SDL_free)> data(
      SDL_LoadFile(pathToUtf8(file).c_str(), &size), SDL_free);
  if (!data) {
    throw std::runtime_error(SDL_GetError());
  }
  const auto *begin = static_cast<const std::uint8_t *>(data.get());
  return {begin, begin + size};
}
void writeFile(const std::filesystem::path &file,
               std::span<const std::uint8_t> bytes) {
  if (!SDL_SaveFile(pathToUtf8(file).c_str(), bytes.data(), bytes.size())) {
    throw std::runtime_error(SDL_GetError());
  }
}
SDL_Window *createDesktopWindow(std::string_view title, int width, int height) {
  const std::string name(title);
  auto *window =
      SDL_CreateWindow(name.c_str(), width, height,
                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (window) {
    SDL_SetWindowMinimumSize(window, 640, 360);
    SDL_SetWindowAspectRatio(window, 16.f / 9, 16.f / 9);
  }
  return window;
}
struct LifecycleMonitor::Impl {
  std::mutex mutex;
  std::vector<LifecycleEvent> events;
  static bool SDLCALL watch(void *userdata, SDL_Event *event) {
    const auto change = classifyLifecycleEvent(*event);
    if (change != LifecycleEvent::None) {
      auto &self = *static_cast<Impl *>(userdata);
      std::lock_guard lock(self.mutex);
      self.events.push_back(change);
    }
    return true;
  }
};
LifecycleMonitor::LifecycleMonitor() : impl_(std::make_unique<Impl>()) {
  if (!SDL_AddEventWatch(Impl::watch, impl_.get())) {
    throw std::runtime_error(SDL_GetError());
  }
}
LifecycleMonitor::~LifecycleMonitor() {
  SDL_RemoveEventWatch(Impl::watch, impl_.get());
}
std::vector<LifecycleEvent> LifecycleMonitor::takeEvents() {
  std::lock_guard lock(impl_->mutex);
  return std::exchange(impl_->events, {});
}
} // namespace dnx::platform
