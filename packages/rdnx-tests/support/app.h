#pragma once
#include "dnx/app.h"
#include "fixtures.h"
#include "wait.h"
#include <optional>

namespace test {
class AppFixture {
public:
  TempDirectory directory;
  const std::filesystem::path settingsFile = directory.path / "settings.json";
  dnx::App app;
  explicit AppFixture(
      std::optional<std::filesystem::path> packages = std::nullopt) {
    const auto isolatedPackages = directory.path / "music";
    std::filesystem::create_directory(isolatedPackages);
    expect(app.init(dnx::ResourceId("packages/index.json"), settingsFile,
                    packages.value_or(isolatedPackages)),
           "application fixture initializes");
    app.setFrameMode(dnx::FrameMode::Fps60, false);
  }
};
// Pump real frames only for integration contracts. Pure rules advance time by
// passing dt directly; they must not use this application fixture.
template <class Predicate>
void waitFor(dnx::App &app, Predicate ready, std::chrono::milliseconds timeout,
             std::string_view message,
             std::source_location at = std::source_location::current()) {
  waitUntil(ready, timeout, [&] { app.runFor(.2); }, message, at);
}
} // namespace test
int sampleSong(dnx::App &app);
void click(dnx::App &app, float x, float y, bool touch = false,
           Uint8 button = SDL_BUTTON_LEFT);
void waitForGameplayPlayback(dnx::App &app);
void finger(dnx::App &app, SDL_EventType type, float x, float y,
            Uint64 timestamp);
