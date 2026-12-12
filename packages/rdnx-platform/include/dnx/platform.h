#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dnx::platform {
using FileBytes = std::vector<std::uint8_t>;

enum class LifecycleEvent { None, Suspend, Resume };

void initialize();
std::filesystem::path settingsFile();
std::filesystem::path musicPackagesDirectory();
std::filesystem::path themesDirectory();
std::vector<std::filesystem::path>
discoverThemes(const std::filesystem::path &directory);
std::string packageId(const std::filesystem::path &source);
std::vector<std::filesystem::path>
discoverMusicPackages(const std::filesystem::path &directory);
FileBytes readFile(const std::filesystem::path &file);
void writeFile(const std::filesystem::path &file,
               std::span<const std::uint8_t> bytes);
SDL_Window *createWindow(std::string_view title, int width, int height);
#ifdef SDL_PLATFORM_OPENHARMONY
enum class GameScene { Ended = 0, Startup = 1, Menu = 4, Loading = 5, Playing = 7 };
void reportGameScene(GameScene scene);
#endif

class LifecycleMonitor {
public:
  LifecycleMonitor();
  ~LifecycleMonitor();
  std::vector<LifecycleEvent> takeEvents();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace dnx::platform
