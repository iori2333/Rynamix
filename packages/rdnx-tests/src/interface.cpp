#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "dnx/ui_widgets.h"
#include "interface/scenarios.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <imgui.h>
#include <print>
#include <stdexcept>
#include <string_view>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int sampleSong(dnx::App &app) {
  const auto &songs = app.state().library.songs;
  const auto sample =
      std::ranges::find(songs, "_song_hemisphere", &dnx::SongEntry::id);
  expect(sample != songs.end(),
         "Hemisphere exists in the built-in music package");
  return static_cast<int>(sample - songs.begin());
}
void click(dnx::App &app, float x, float y, bool touch, Uint8 button) {
  if (app.transitioning()) {
    app.runFor(dnx::SceneTransition::inDuration + .25);
  }
  // Gameplay controls and decoration panels animate after release. Keep their
  // settling interval; ordinary menu controls only need input/render frames.
  const bool animatedControl = app.stage() == dnx::Stage::Gameplay ||
                               app.stage() == dnx::Stage::Decorations;
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  event.motion.which = touch ? SDL_TOUCH_MOUSEID : 0;
  event.motion.x = x;
  event.motion.y = y;
  SDL_PushEvent(&event);
  event = {};
  event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  event.button.which = touch ? SDL_TOUCH_MOUSEID : 0;
  event.button.button = button;
  event.button.x = x;
  event.button.y = y;
  event.button.down = true;
  SDL_PushEvent(&event);
  app.runFor(.12);
  event.type = SDL_EVENT_MOUSE_BUTTON_UP;
  event.button.down = false;
  SDL_PushEvent(&event);
  app.runFor(animatedControl ? .45 : .25);
  if (app.transitioning()) {
    app.runFor(dnx::SceneTransition::inDuration + .25);
  }
}
void waitForGameplayPlayback(dnx::App &app) {
  for (int i = 0; i < 14 && !app.state().playing; ++i) {
    app.runFor(.2);
  }
  expect(app.state().playing, "gameplay starts after the lead-in");
}

void finger(dnx::App &app, SDL_EventType type, float x, float y,
            Uint64 timestamp) {
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  int width = 0, height = 0;
  expect(SDL_GetWindowSize(window, &width, &height) && width > 0 && height > 0,
         "the window is available for finger input");
  SDL_Event event{};
  event.type = type;
  event.tfinger.timestamp = timestamp;
  event.tfinger.windowID = SDL_GetWindowID(window);
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = 2;
  event.tfinger.x = x / width;
  event.tfinger.y = y / height;
  SDL_PushEvent(&event);
}

int main(int argc, char **argv) try {
  dnx::App app;
  const auto settingsFile =
      std::filesystem::temp_directory_path() /
      std::format("rynamix-interface-{}.json",
                  std::chrono::steady_clock::now().time_since_epoch().count());
  const bool packages = argc > 1 && std::string_view(argv[1]) == "--packages";
  const bool singles = argc > 1 && std::string_view(argv[1]) == "--singles";
  const auto externalDirectory =
      (packages || singles)
          ? std::optional(std::filesystem::path(DNX_MUSIC_FIXTURES) /
                          (singles ? "singles" : "external"))
          : std::nullopt;
  expect(app.init(dnx::ResourceId("packages/index.json"), settingsFile,
                  externalDirectory),
         "app initialization");
  if (argc > 1 && std::string_view(argv[1]) == "--system-audio") {
    runSystemAudio(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--tutorial") {
    runTutorial(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--localization") {
    runLocalization(app, settingsFile);
    return 0;
  }
  if (packages) {
    runMusicPackages(app, settingsFile);
    return 0;
  }
  if (singles) {
    runStandaloneSongs(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--lifecycle") {
    runLifecycle(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--preferences") {
    runPreferences(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--display") {
    runDisplay(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--navigation") {
    runNavigation(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--decorations") {
    runDecorations(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--sort") {
    runSorting(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--pause") {
    runPause(app, settingsFile);
    return 0;
  }

  app.setFrameMode(dnx::FrameMode::Fps60, false);
  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::FullAuto;
  expect(app.loadChartAt(sampleSong(app), 0), "results sample chart loads");
  app.setStage(dnx::Stage::Gameplay);
  const double fullDuration = app.state().audio.duration();
  app.seekBars(app.state().chart.lastNoteTime() + app.state().windows.miss +
               .01);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.3);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing,
         "full combo enters an ending animation before results");
  expect(!app.state().audio.isLooping() &&
             std::abs(app.state().audio.duration() - fullDuration) < .001,
         "success animation keeps the song track until completion");
  expect(app.state().audio.isPlaying(),
         "success banner begins on the final judgment before the song ends");
  app.runFor(dnx::GameplayEnding::successDuration + .1);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().audio.isPlaying(),
         "completed banner waits while the song continues");
  app.state().audio.seek(fullDuration - .08);
  app.runFor(1.2);
  expect(app.stage() == dnx::Stage::Results && !app.state().playing,
         "success animation completes into results");
  const auto finalScore = app.results().score();
  expect(
      finalScore.total > 0 && finalScore.perfect == finalScore.total &&
          finalScore.miss == 0,
      "result preserves complete FULL AUTO judgments including hold releases");
  expect(finalScore.value() == 1000000 && finalScore.grade() == dnx::Grade::O,
         "result score and original O rank use the scoring rules");
  expect(app.state().audio.isLooping() && app.state().audio.isPlaying() &&
             app.state().audio.duration() < fullDuration,
         "results starts the looping original result BGM");
  app.runFor(.05);
  expect(app.results().score().value() == finalScore.value(),
         "result BGM does not advance the completed score");
  click(app, 900, 650, true);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing &&
             !app.state().audio.isPlaying() && !app.state().audio.isLooping(),
         "result retry returns to the silent lead-in");
  waitForGameplayPlayback(app);
  expect(app.state().playing && app.state().audio.isPlaying(),
         "result retry starts the full song after the lead-in");
  expect(std::abs(app.state().audio.duration() - fullDuration) < .001 &&
             app.state().audio.position() < 1,
         "retry replaces result BGM with full song audio");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("interface checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "interface check failed: {}", error.what());
  return 1;
}
