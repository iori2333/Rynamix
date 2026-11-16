#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace dnx::platform {
using FileBytes = std::vector<std::uint8_t>;

enum class LifecycleEvent { None, Suspend, Resume };

void initialize();
std::filesystem::path assetsDirectory();
std::filesystem::path settingsFile();
FileBytes readFile(const std::filesystem::path &file);
void writeFile(const std::filesystem::path &file,
               std::span<const std::uint8_t> bytes);
SDL_Window *createWindow(std::string_view title, int width, int height);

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
