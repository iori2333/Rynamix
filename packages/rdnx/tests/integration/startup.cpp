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
    app.setFrameMode(dnx::FrameMode::Unlimited, false);
    expect(app.stage() == dnx::Stage::Startup && !app.state().libraryLoaded,
           "startup appears before content is published");
    expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
           "intro loops while loading");
    if (!firstLaunch) {
      test::waitFor(
          app,
          [&] {
            return app.state().libraryLoaded &&
                   app.state().audio.position() > .05;
          },
          std::chrono::seconds(5),
          "loaded content waits while intro keeps playing");
      expect(app.stage() == dnx::Stage::Startup && !app.transitioning() &&
                 app.state().audio.isLooping(),
             "loaded content waits for user input");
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
    test::waitStep(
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
      test::waitStep(
          app, [&] { return app.state().session.playing(); },
          std::chrono::seconds(5),
          "first-run tutorial starts after the lead-in");
      app.seekBars(dnx::chartBars(app.state().audio.duration() - .05,
                                  app.state().session.chart()));
      test::waitFor(
          app,
          [&] {
            return app.stage() != dnx::Stage::Gameplay || app.transitioning();
          },
          std::chrono::seconds(5), "first-run tutorial reaches completion");
      test::waitStep(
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
    test::waitStep(
        app,
        [&] {
          return app.state().audio.isPlaying() && app.state().audio.isLooping();
        },
        std::chrono::seconds(5),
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
    app.setFrameMode(dnx::FrameMode::Unlimited, false);
    test::waitStep(
        app, [&] { return test::startupDialogOpen(app); },
        std::chrono::seconds(5), "broken package opens the startup dialog");
    if (!retry) {
      click(app, 50, 50);
      expect(app.stage() == dnx::Stage::Startup && !app.state().libraryLoaded,
             "tapping outside the dialog cannot accept partial content");
    }
    if (retry) {
      std::filesystem::copy_file(
          packages.parent_path() / "repaired.json",
          music / "bad/songs/legacy/song.json",
          std::filesystem::copy_options::overwrite_existing);
    }
    const float x = retry ? 700 : 1200;
    finger(app, SDL_EVENT_FINGER_DOWN, x, 620, SDL_GetTicksNS());
    test::stepFrame(app, 0);
    finger(app, SDL_EVENT_FINGER_UP, x, 620, SDL_GetTicksNS());
    test::waitStep(
        app, [&] { return app.state().libraryLoaded; }, std::chrono::seconds(5),
        "resolve the package dialog by touch");
    const auto &loaded = app.state().library.packages;
    const auto count = [&](std::string_view id) {
      return std::ranges::count(loaded, id, &dnx::MusicPackage::id);
    };
    expect(count("good") == 1 && count("bad") == (retry ? 1 : 0),
           "retry reads repaired content and skip keeps only healthy packages");
    if (!retry) {
      test::waitStep(
          app, [&] { return app.stage() == dnx::Stage::SongSelect; },
          std::chrono::seconds(5), "skip continues to song selection");
    }
    app.shutdown();
  }

  {
    const auto noTutorialAssets = directory / "assets-no-tutorial";
    dnx::resources().extractArchive(DNX_TEST_ARCHIVE, noTutorialAssets);
    std::filesystem::remove_all(noTutorialAssets / "tutorial");
    dnx::resources().useSource(noTutorialAssets);

    const auto freshDir = directory / "fresh-no-tutorial";
    std::filesystem::create_directories(freshDir);
    const auto freshSettings = freshDir / "settings.json";
    preferences.save(freshSettings);

    dnx::App app;
    expect(app.init(dnx::StartupMode::Interactive, test::catalog, freshSettings,
                    packages, freshDir / "themes"),
           "startup initializes without tutorial assets");
    app.setFrameMode(dnx::FrameMode::Unlimited, false);
    expect(!app.tutorialAvailable(dnx::TutorialKind::Basic) &&
               !app.tutorialAvailable(dnx::TutorialKind::Advanced),
           "missing tutorial files are reported unavailable");
    SDL_Event input{};
    input.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    input.button.button = SDL_BUTTON_LEFT;
    input.button.down = true;
    input.button.windowID = SDL_GetWindowID(app.state().render.window());
    SDL_PushEvent(&input);
    test::waitStep(
        app,
        [&] {
          return app.stage() != dnx::Stage::Startup && !app.transitioning();
        },
        std::chrono::seconds(5),
        "first-run startup without tutorial transitions to selection");
    expect(app.stage() == dnx::Stage::SongSelect && !app.state().tutorial,
           "first launch skips tutorial when tutorial assets are absent");

    app.setStage(dnx::Stage::Settings);
    test::stepFrame(app, 0);
    click(app, 145, 978);
    click(app, 400, 978);
    app.startTutorial(dnx::TutorialKind::Basic);
    app.startTutorial(dnx::TutorialKind::Advanced);
    test::stepFrame(app, 0);
    expect(app.stage() == dnx::Stage::Settings && !app.state().tutorial &&
               !app.transitioning(),
           "settings blocks tutorial entry when tutorial assets are absent");
    app.shutdown();
  }

  std::println("startup loading, input gates, audio and transitions passed");
  return 0;
}
