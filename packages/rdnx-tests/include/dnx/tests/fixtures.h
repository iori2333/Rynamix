#pragma once

#include <atomic>
#include <chrono>
#include <filesystem>

#include <dnx/tests/test.h>

namespace test {
// Own a newly-created directory only. App databases must live beside settings
// inside this directory, never directly in the process-wide temp directory.
class TempDirectory {
  static std::filesystem::path create() {
    static std::atomic<unsigned> sequence = 0;
    for (int attempt = 0; attempt < 100; ++attempt) {
      const auto candidate =
          std::filesystem::temp_directory_path() /
          std::format(
              "rdnx-test-{}-{}",
              std::chrono::steady_clock::now().time_since_epoch().count(),
              sequence++);
      if (std::filesystem::create_directory(candidate)) {
        return candidate;
      }
    }
    throw std::runtime_error("cannot create isolated test directory");
  }

public:
  const std::filesystem::path path = create();
  TempDirectory() = default;
  TempDirectory(const TempDirectory &) = delete;
  TempDirectory &operator=(const TempDirectory &) = delete;

  ~TempDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};
} // namespace test
