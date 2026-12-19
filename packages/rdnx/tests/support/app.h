#pragma once

#include <dnx/app.h>
#include <dnx/tests/fixtures.h>
#include <dnx/tests/wait.h>
#include "test_assets.h"

namespace dnx {
// Only fixture setup and deterministic simulation need writable app state.
struct AppTestAccess {
  static AppState &state(App &app) { return app.state_; }
  static void stepFrame(App &app, double dt) { app.stepFrame(dt); }
  static bool startupDialogOpen(const App &app);
};
} // namespace dnx

namespace test {
inline dnx::AppState &fixtureState(dnx::App &app) {
  return dnx::AppTestAccess::state(app);
}

inline bool startupDialogOpen(const dnx::App &app) {
  return dnx::AppTestAccess::startupDialogOpen(app);
}

inline void stepFrame(dnx::App &app, double dt = 0) {
  dnx::AppTestAccess::stepFrame(app, dt);
}

inline void advance(dnx::App &app, double seconds, double dt = .05) {
  for (double remaining = seconds; remaining > 0; remaining -= dt) {
    stepFrame(app, std::min(dt, remaining));
  }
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
    app.setFrameMode(dnx::FrameMode::Unlimited, false);
  }
};

// Pump real frames only for integration contracts. Pure rules advance time by
// passing dt directly; they must not use this application fixture.
template <class Predicate>
void waitFor(dnx::App &app, Predicate ready, std::chrono::milliseconds timeout,
             std::string_view message,
             std::source_location at = std::source_location::current()) {
  waitUntil(ready, timeout, [&] { app.runFor(.01); }, message, at);
}

// Advance deterministic simulation frames while allowing background workers to
// finish.
template <class Predicate>
void waitStep(dnx::App &app, Predicate ready, std::chrono::milliseconds timeout,
              std::string_view message, double dt = .5,
              std::source_location at = std::source_location::current()) {
  waitUntil(
      ready, timeout,
      [&] {
        stepFrame(app, dt);
        std::this_thread::yield();
      },
      message, at);
}

inline void
waitTransition(dnx::App &app,
               std::source_location at = std::source_location::current()) {
  waitStep(
      app, [&] { return !app.transitioning(); }, std::chrono::seconds(5),
      "scene transition releases the next input", .5, at);
}
} // namespace test
int sampleSong(dnx::App &app);
void click(dnx::App &app, float x, float y, bool touch = false,
           Uint8 button = SDL_BUTTON_LEFT);
void finger(dnx::App &app, SDL_EventType type, float x, float y,
            Uint64 timestamp);
