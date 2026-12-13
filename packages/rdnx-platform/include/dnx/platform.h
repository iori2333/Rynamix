#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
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

// Same epoch and resolution as the timestamps on pointer events.
using Ticks = std::chrono::duration<std::uint64_t, std::nano>;
Ticks ticks();

struct LocalDateTime {
  int year, month, day, hour, minute, second;
};

std::optional<LocalDateTime> localTime(std::chrono::milliseconds unixTime);
int compareUtf8IgnoreCase(const std::string &left, const std::string &right);
std::uint32_t crc32(std::span<const std::uint8_t> bytes);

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
