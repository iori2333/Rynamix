#include "app.h"
#include "dnx/app.h"
#include "dnx/game/note_geometry.h"
#include "dnx/json.h"
#include "dnx/platform.h"
#include <chrono>
#include <filesystem>
#include <format>
#include <nlohmann/json.hpp>
#include <print>
#include <stdexcept>

namespace {
void checkTutorialHints() {
  using namespace dnx;
  const auto hints = nlohmann::json::parse(R"([
    {"bar":0,"text":{"en":"Start","ja":"A"}},
    {"bar":2.75,"text":{"en":"Next","ja":"B"}}
  ])");
  const TutorialHints english(hints, Language::English);
  const TutorialHints japanese(hints, Language::Japanese);
  expect(english.at(-.1) == "Start" && english.at(2.749) == "Start" &&
             english.at(2.75) == "Next" && english.at(50) == "Next" &&
             japanese.at(2.75) == "B" && japanese.at(0) == "A",
         "localized hints follow fractional bars, including backward seeks");
  for (const auto &bad :
       {R"([])", R"([{"bar":1,"text":{"en":"A"}}])", R"([{"bar":0,"text":{}}])",
        R"([{"bar":0,"text":{"en":"A"}},{"bar":0,"text":{"en":"B"}}])"}) {
    bool rejected = false;
    try {
      TutorialHints invalid(nlohmann::json::parse(bad), Language::English);
    } catch (const std::exception &) {
      rejected = true;
    }
    expect(rejected, "reject missing text and invalid tutorial timelines");
  }
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  checkTutorialHints();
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
          app, [&] { return app.state().session.playing(); },
          std::chrono::seconds(5),
          "first-run tutorial starts after the lead-in");
      const auto &tutorial = test::tutorial;
      const auto data = dnx::readJson(tutorial);
      for (const auto language : dnx::languages) {
        const auto [chart, hints, audio] =
            dnx::loadTutorial(tutorial, language);
        expect(audio == tutorial.parent() / data.at("audio").get<std::string>(),
               "tutorial music is relative to its definition");
        const auto tag = dnx::languageTag(language);
        expect(chart.songName == data.at("song").at(tag).get<std::string>(),
               "localized tutorial title");
        for (const auto &item : data.at("hints"))
          expect(hints.at(item.at("bar").get<double>()) ==
                     item.at("text").at(tag).get<std::string>(),
                 "localized tutorial hint at its declared start bar");
      }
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
  std::println("startup loading, input gates, audio and transitions passed");
  return 0;
}
