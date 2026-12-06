#include "app.h"
#include "dnx/app.h"
#include "dnx/note_geometry.h"
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>

namespace {} // namespace

int testMain(int, char **) {
  test::TempDirectory profile;
  const auto &directory = profile.path;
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
    test::waitFor(
        app,
        [&] {
          return app.stage() != dnx::Stage::Startup && !app.transitioning();
        },
        std::chrono::seconds(5),
        "startup activation finishes loading and transition");
    expect(std::filesystem::is_regular_file(database),
           "entering the game initializes its database");
    if (firstLaunch) {
      expect(app.stage() == dnx::Stage::Gameplay && !app.transitioning() &&
                 app.state().tutorial,
             "the new database routes the first activation directly to the "
             "tutorial");
      test::waitFor(
          app, [&] { return app.state().playing; }, std::chrono::seconds(5),
          "first-run tutorial starts after the lead-in");
      app.seekBars(dnx::chartBars(app.state().audio.duration() - .15,
                                  app.state().chart));
      test::waitFor(
          app,
          [&] {
            return app.stage() != dnx::Stage::Gameplay && !app.transitioning();
          },
          std::chrono::seconds(5),
          "first-run tutorial completes into selection");
    }
    expect(
        app.state().libraryLoaded && app.stage() == dnx::Stage::SongSelect &&
            !app.transitioning() && !app.state().tutorial,
        "tutorial completion and subsequent startup both enter song selection");
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
           "song preview replaces intro and loops after entering the library");
    app.shutdown();
  }
  std::println("startup loading, input gates, audio and transitions passed");
  return 0;
}
