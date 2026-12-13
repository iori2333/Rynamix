#pragma once

#include <dnx/app.h>
#include <dnx/tests/fixtures.h>
#include <dnx/tests/wait.h>
#include "test_assets.h"

namespace dnx {
// Only fixture setup and deterministic simulation need writable app state.
struct AppTestAccess {
  static AppState &state(App &app) { return app.state_; }
};
} // namespace dnx

namespace test {
inline dnx::AppState &fixtureState(dnx::App &app) {
  return dnx::AppTestAccess::state(app);
}

bool initApp(dnx::App &app, const std::filesystem::path &settings,
             dnx::StartupMode mode = dnx::StartupMode::Direct,
             const std::filesystem::path &music = {},
             const std::filesystem::path &themes = {});

class AppFixture {
public:
  TempDirectory directory;
  const std::filesystem::path settingsFile = directory.path / "settings.json";
  dnx::App app;

  AppFixture() {
    expect(initApp(app, settingsFile), "application fixture initializes");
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
void finger(dnx::App &app, SDL_EventType type, float x, float y,
            Uint64 timestamp);
