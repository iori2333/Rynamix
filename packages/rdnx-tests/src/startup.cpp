#include "dnx/app.h"
#include "dnx/note_geometry.h"
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>

namespace {
void expect(bool value, const char *message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}
} // namespace

int main() try {
  const auto directory =
      std::filesystem::temp_directory_path() /
      std::format("rdnx-startup-{}",
                  std::chrono::steady_clock::now().time_since_epoch().count());
  expect(std::filesystem::create_directory(directory),
         "create a fresh startup profile");
  const auto settings = directory / "settings.json";
  const auto database = directory / "replays.sqlite3";
  const auto packages = std::filesystem::path(DNX_MUSIC_FIXTURES) / "external";
  dnx::ViewerSettings preferences;
  preferences.librarySelection.filter = dnx::MusicFilter::BuiltIn;
  preferences.save(settings);
  for (bool firstLaunch : {true, false}) {
    dnx::App app;
    expect(app.init(dnx::ResourceId("packages/index.json"), settings, packages,
                    dnx::StartupMode::Interactive),
           "startup initializes");
    expect(app.stage() == dnx::Stage::Startup && !app.state().libraryLoaded,
           "startup appears before content is published");
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
           "intro loops while loading");
    if (!firstLaunch) {
      app.runFor(.8);
      expect(app.stage() == dnx::Stage::Startup && app.state().libraryLoaded &&
                 !app.transitioning(),
             "loaded content waits for user input");
      expect(app.state().audio.position() > .2 && app.state().audio.isLooping(),
             "intro keeps playing until the user activates the screen");
    }
    SDL_Event input{};
    if (firstLaunch) {
      input.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
      input.button.button = SDL_BUTTON_LEFT;
      input.button.down = true;
      input.button.windowID =
          SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
    } else {
      input.type = SDL_EVENT_FINGER_DOWN;
      input.tfinger.x = .5;
      input.tfinger.y = .5;
      input.tfinger.windowID =
          SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
    }
    SDL_PushEvent(&input);
    for (int i = 0; i < 20 && (app.stage() == dnx::Stage::Startup || app.transitioning()); ++i) {
      app.runFor(.2);
    }
    expect(std::filesystem::is_regular_file(database),
           "entering the game initializes its database");
    if (firstLaunch) {
      expect(app.stage() == dnx::Stage::Gameplay && !app.transitioning() && app.state().tutorial,
             "the new database routes the first activation directly to the tutorial");
      for (int i = 0; i < 10 && !app.state().playing; ++i) {
        app.runFor(.2);
      }
      expect(app.state().playing, "the first-run tutorial starts after the lead-in");
      app.seekBars(dnx::chartBars(app.state().audio.duration() - .15,
                                  app.state().chart));
      for (int i = 0; i < 15 && (app.stage() == dnx::Stage::Gameplay || app.transitioning()); ++i) {
        app.runFor(.2);
      }
    }
    expect(
        app.state().libraryLoaded && app.stage() == dnx::Stage::SongSelect && !app.transitioning() &&
            !app.state().tutorial,
        "tutorial completion and subsequent startup both enter song selection");
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
           "song preview replaces intro and loops after entering the library");
    app.shutdown();
  }
  std::filesystem::remove(settings);
  std::filesystem::remove(database);
  std::filesystem::remove(directory);
  std::println("startup loading, input gates, audio and transitions passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "startup: {}", error.what());
  return 1;
}
