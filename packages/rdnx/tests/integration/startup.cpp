#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>

#include <dnx/app.h>
#include <dnx/game/chart_rules.h>
#include <dnx/platform.h>
#include "app.h"

int testMain() {
  dnx::platform::initialize();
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
    expect(
        test::initApp(app, settings, dnx::StartupMode::Interactive, packages),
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
      input.button.windowID = SDL_GetWindowID(app.state().render.window());
    } else {
      input.type = SDL_EVENT_FINGER_DOWN;
      input.tfinger.x = .5;
      input.tfinger.y = .5;
      input.tfinger.windowID = SDL_GetWindowID(app.state().render.window());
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
          app, [&] { return app.state().session.playing(); },
          std::chrono::seconds(5),
          "first-run tutorial starts after the lead-in");
      app.seekBars(dnx::chartBars(app.state().audio.duration() - .15,
                                  app.state().session.chart()));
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

  for (bool retry : {false, true}) {
    const auto music = directory / (retry ? "retry" : "skip");
    std::filesystem::copy(packages.parent_path() / "broken", music,
                          std::filesystem::copy_options::recursive);
    dnx::App app;
    expect(test::initApp(app, settings, dnx::StartupMode::Interactive, music),
           "a broken package does not prevent startup");
    app.runFor(.5);
    click(app, 50, 50);
    expect(app.stage() == dnx::Stage::Startup && !app.state().libraryLoaded,
           "tapping outside the dialog cannot accept partial content");
    if (retry) {
      std::filesystem::copy_file(
          packages.parent_path() / "repaired.json",
          music / "bad/songs/legacy/song.json",
          std::filesystem::copy_options::overwrite_existing);
    }
    const float x = retry ? 700 : 1200;
    finger(app, SDL_EVENT_FINGER_DOWN, x, 620, SDL_GetTicksNS());
    app.runFor(.05);
    finger(app, SDL_EVENT_FINGER_UP, x, 620, SDL_GetTicksNS());
    test::waitFor(
        app, [&] { return app.state().libraryLoaded; }, std::chrono::seconds(5),
        "resolve the package dialog by touch");
    const auto &loaded = app.state().library.packages;
    const auto count = [&](std::string_view id) {
      return std::ranges::count(loaded, id, &dnx::MusicPackage::id);
    };
    expect(count("good") == 1 && count("bad") == (retry ? 1 : 0),
           "retry reads repaired content and skip keeps only healthy packages");
    if (!retry) {
      test::waitFor(
          app, [&] { return app.stage() == dnx::Stage::SongSelect; },
          std::chrono::seconds(5), "skip continues to song selection");
    }
    app.shutdown();
  }

  std::println("startup loading, input gates, audio and transitions passed");
  return 0;
}
