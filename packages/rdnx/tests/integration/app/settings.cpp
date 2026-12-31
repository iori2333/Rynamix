#include <cmath>
#include <filesystem>
#include <format>

#include <dnx/platform.h>
#include <dnx/window.h>
#include "app.h"

namespace {
void scrollSettings(dnx::App &app, float steps) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_WHEEL;
  event.wheel.windowID = SDL_GetWindowID(app.state().render.window());
  event.wheel.mouse_x = 300;
  event.wheel.mouse_y = 450;
  event.wheel.y = -steps;
  SDL_PushEvent(&event);
  app.runFor(0);
}

void exerciseTouchUi(dnx::App &app) {
  test::stepFrame(app, 0);
  click(app, 1800, 89);
  expect(app.stage() == dnx::Stage::Settings,
         "library opens the native page through a transition");
  test::stepFrame(app, 0);

  const auto percent = app.state().settings.gameplayBackgroundTransparency;
  const auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 900, 483, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 1500, 488, now + 20 * SDL_NS_PER_MS);
  test::stepFrame(app, 0);
  expect(app.state().settings.gameplayBackgroundTransparency == percent,
         "drag has not committed yet");

  finger(app, SDL_EVENT_FINGER_UP, 1500, 488, SDL_GetTicksNS());
  test::stepFrame(app, 0);
  expect(app.state().settings.gameplayBackgroundTransparency != percent,
         "native settings commits horizontal drag");
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  test::TempDirectory profile;
  const auto themeCopy = profile.path / "themes";
  std::filesystem::copy(std::filesystem::path(DNX_THEME_FIXTURES), themeCopy,
                        std::filesystem::copy_options::recursive);
  App app;
  const auto settingsFile = profile.path / "settings.json";
  expect(test::initApp(app, settingsFile, StartupMode::Direct, {}, themeCopy),
         "settings with isolated themes");
  app.setFrameMode(FrameMode::Unlimited, false);
  exerciseTouchUi(app);
  near(ViewerSettings::load(settingsFile).gameplayBackgroundTransparency,
       app.state().settings.gameplayBackgroundTransparency, .001,
       "slider release saves before leaving");

  click(app, 1410, 248);
  expect(app.state().settings.language == languages[2],
         "language updates preserve the form");
  click(app, 855, 248);
  expect(app.state().settings.language == Language::English, "select English");
  click(app, 1132, 341);
  expect(app.state().settings.frameMode == FrameMode::Fps120 &&
             app.state().render.device().frameMode() == FrameMode::Fps120,
         "apply frame mode immediately");
  app.setFrameMode(FrameMode::Unlimited, false);
  const bool indicatorBefore = app.state().settings.apFcIndicator;
  click(app, 300, 576);
  expect(ViewerSettings::load(settingsFile).apFcIndicator == !indicatorBefore,
         "tapping toggle row flips and saves boolean setting");
  scrollSettings(app, 8);
  // Open Packs & Themes management page via Settings row and return.
  const bool previewPlayingBefore = app.state().audio.isPlaying();
  click(app, 1000, 275);
  expect(app.stage() == Stage::Packages,
         "settings content row opens packages management page");
  expect(!previewPlayingBefore || app.state().audio.isPlaying(),
         "entering packages management keeps preview BGM playing");
  click(app, 1800, 89);
  expect(app.stage() == Stage::Settings,
         "closing packages management page returns to settings");
  expect(!previewPlayingBefore || app.state().audio.isPlaying(),
         "returning from packages management keeps preview BGM playing");

  // Open audio latency calibration, verify adjustment + apply in runLoop, and
  // confirm preview BGM restores on return.
  app.openCalibration();
  test::waitTransition(app);
  expect(app.stage() == Stage::Calibration && app.state().audio.isPlaying() &&
             app.state().audio.isLooping(),
         "calibration stage loops its built-in audio track");
  const auto pushClick = [&](float x, float y) {
    const auto pixel = app.state().render.viewport().toPixels({x, y});
    const auto size = dnx::platform::windowMetrics(app.state().render.window());
    const float wx = pixel.x * float(size->width) / size->pixelWidth;
    const float wy = pixel.y * float(size->height) / size->pixelHeight;
    const auto winId = SDL_GetWindowID(app.state().render.window());
    for (auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event e{};
      e.type = type;
      e.button.windowID = winId;
      e.button.button = SDL_BUTTON_LEFT;
      e.button.x = wx;
      e.button.y = wy;
      SDL_PushEvent(&e);
      app.runFor(0);
    }
  };
  pushClick(1660, 883);
  pushClick(1770, 978);
  test::waitTransition(app);
  expect(app.stage() == Stage::Settings &&
             app.state().settings.audioOffsetMs == 10 &&
             ViewerSettings::load(settingsFile).audioOffsetMs == 10,
         "calibration buttons apply and persist offset through runLoop");
  test::waitFor(
      app,
      [&] { return !previewPlayingBefore || app.state().audio.isPlaying(); },
      std::chrono::seconds(2),
      "returning from calibration restores preview BGM");
  test::fixtureState(app).settings.audioOffsetMs = 0;
  app.saveSettings();

  const auto activeDriver = app.state().render.driverName();
  click(app, 1000, 366);
  click(app, 1000, 522);
  expect(ViewerSettings::load(settingsFile).rendererBackend ==
                 Renderer::availableDrivers().front() &&
             app.state().render.driverName() == activeDriver,
         "save renderer for next restart");
  click(app, 1271, 565);
  near(ViewerSettings::load(settingsFile).volume, .5, .001,
       "tapping the middle of the volume slider saves the value");
  test::fixtureState(app).settings.unlockedDecorations = {"fixture"};
  test::fixtureState(app).settings.enabledThemes = {
      app.state().themes.entries.at(1).id};
  test::fixtureState(app).refreshTheme();
  test::fixtureState(app).settings.debugHud = true;
  app.applySettings(true);
  const auto selection = app.state().settings.librarySelection.songKey;
  const auto savedThemes = app.state().settings.enabledThemes;
  click(app, 1480, 978);
  expect(app.state().settings.debugHud &&
             app.state().settings.enabledThemes == savedThemes,
         "reset opens confirmation before changing settings");
  click(app, 720, 620);
  expect(app.state().settings.debugHud &&
             app.state().settings.enabledThemes == savedThemes,
         "canceling reset confirmation preserves settings");
  click(app, 1480, 978);
  click(app, 1200, 620);
  const auto reset = ViewerSettings::load(settingsFile);
  expect(reset.frameMode == ViewerSettings{}.frameMode &&
             reset.language == Language::English &&
             reset.enabledThemes.empty() && reset.rendererBackend == "auto" &&
             !reset.debugHud && reset.librarySelection.songKey == selection &&
             reset.unlockedDecorations == std::vector<std::string>{"fixture"},
         "confirming reset saves defaults and preserves profile");
  app.setFrameMode(FrameMode::Unlimited, false);
  click(app, 145, 978);
  expect(app.stage() == Stage::Gameplay && app.state().tutorial.has_value(),
         "tutorial action reaches gameplay");
  app.setStage(Stage::Settings);
  test::stepFrame(app, 0);
  expect(!app.state().tutorial && app.stage() == Stage::Settings,
         "settings remounts after tutorial");
  app.startTutorial(TutorialKind::Advanced);
  test::waitTransition(app);
  expect(app.stage() == Stage::Gameplay && app.state().tutorial.has_value() &&
             app.state().session.chart().level == 12,
         "advanced tutorial loads its own chart definition");
  app.setStage(Stage::Settings);
  test::stepFrame(app, 0);

  const auto themeCountBefore = app.state().themes.entries.size();
  test::fixtureState(app).settings.enabledThemes = {"archive"};
  app.onThemeStackChanged();
  app.saveSettings();
  test::stepFrame(app, 0);
  app.requestDeleteTheme("archive");
  test::stepFrame(app, 0);
  click(app, 1200, 620);
  test::stepFrame(app, 0);
  expect(app.state().themes.entries.size() == themeCountBefore - 1 &&
             app.state().settings.enabledThemes.empty() &&
             app.state().theme().id == defaultThemeId &&
             ViewerSettings::load(settingsFile).enabledThemes.empty() &&
             !std::filesystem::exists(themeCopy / "archive.zip"),
         "deleting an enabled theme removes it from the stack and falls back "
         "to default");

  test::fixtureState(app).settings.bgmVolume = .35f;
  test::fixtureState(app).settings.hitSoundVolume = .65f;
  app.applySettings(true);
  const auto transparency = app.state().settings.gameplayBackgroundTransparency;
  near(ViewerSettings::load(settingsFile).gameplayBackgroundTransparency,
       transparency, .001, "dragged setting persists");
  click(app, 1740, 978);
  expect(app.stage() == Stage::Settings,
         "quit game opens confirmation before leaving settings");
  click(app, 720, 620);
  expect(app.stage() == Stage::Settings,
         "canceling quit game confirmation keeps settings open");
  const auto themeCountBeforeQuit = app.state().themes.entries.size();
  std::filesystem::copy_file(std::filesystem::path(DNX_THEME_FIXTURES) /
                                 "archive.zip",
                             themeCopy / "archive.zip");
  click(app, 1740, 978);
  click(app, 1200, 620);
  test::waitTransition(app);
  expect(app.stage() == Stage::Startup && app.state().audio.isLooping() &&
             app.state().themes.entries.size() == themeCountBeforeQuit + 1,
         "confirming quit game reloads themes and returns to startup");
  test::waitFor(
      app, [&] { return app.state().libraryLoaded; }, std::chrono::seconds(5),
      "startup reloads library before accepting input");
  click(app, 960, 540);
  test::waitTransition(app);
  expect(app.stage() == Stage::SongSelect,
         "tapping the startup screen re-enters song selection");
  click(app, 1800, 89);
  expect(app.stage() == Stage::Settings, "reopen settings after startup");
  click(app, 1800, 89);
  expect(app.stage() == Stage::SongSelect,
         "native close button returns to library");
  click(app, 1140, 660);
  expect(app.state().settings.gameOptions.mirror, "mouse toggles mirror");
  finger(app, SDL_EVENT_FINGER_DOWN, 1420, 660, SDL_GetTicksNS());
  finger(app, SDL_EVENT_FINGER_UP, 1420, 660, SDL_GetTicksNS());
  test::stepFrame(app, 0);
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.mirror &&
             saved.gameOptions.narrow == NarrowMode::Percent75,
         "mouse and touch changes save the selected game options");
  app.shutdown();

  App reopened;
  expect(test::initApp(reopened, settingsFile), "saved profile reopens");
  reopened.setFrameMode(FrameMode::Unlimited, false);
  expect(reopened.state().settings.gameOptions.mirror &&
             reopened.state().settings.gameOptions.narrow ==
                 saved.gameOptions.narrow,
         "changed game options survive restart");
  near(reopened.state().settings.gameplayBackgroundTransparency, transparency,
       .001, "changed display setting survives restart");
  near(reopened.state().settings.bgmVolume, .35, .001,
       "BGM volume survives restart independently of sound effects");
  near(reopened.state().settings.hitSoundVolume, .65, .001,
       "effect volume survives restart independently of BGM");
  reopened.shutdown();
  return 0;
}
