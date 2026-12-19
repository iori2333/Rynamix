#include <cmath>
#include <filesystem>
#include <format>

#include <dnx/platform.h>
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
  app.runFor(.1);
  app.runFor(0);
  click(app, 1800, 89);
  expect(app.stage() == dnx::Stage::Settings,
         "library opens the native page through a transition");
  app.runFor(0);

  const auto percent = app.state().settings.gameplayBackgroundTransparency;
  auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 450, 660, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 900, 665, now + 20 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_CANCELED, 900, 665, now + 21 * SDL_NS_PER_MS);
  app.runFor(0);
  expect(app.state().settings.gameplayBackgroundTransparency == percent,
         "cancel discards the preview");

  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 450, 660, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 1275, 665, now + 20 * SDL_NS_PER_MS);
  app.runFor(0);
  expect(app.state().settings.gameplayBackgroundTransparency == percent,
         "drag has not committed yet");

  finger(app, SDL_EVENT_FINGER_UP, 1275, 665, SDL_GetTicksNS());
  app.runFor(0);
  expect(app.state().settings.gameplayBackgroundTransparency != percent,
         "native settings commits horizontal drag");
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  test::TempDirectory profile;
  App app;
  const auto settingsFile = profile.path / "settings.json";
  expect(test::initApp(app, settingsFile, StartupMode::Direct, {},
                       DNX_THEME_FIXTURES),
         "settings with isolated themes");
  app.setFrameMode(FrameMode::Fps60, false);
  exerciseTouchUi(app);
  near(ViewerSettings::load(settingsFile).gameplayBackgroundTransparency,
       app.state().settings.gameplayBackgroundTransparency, .001,
       "slider release saves before leaving");

  for (std::size_t i = 1; i < languages.size(); ++i) {
    click(app, 260 + 430 * i, 305);
    expect(app.state().settings.language == languages[i],
           "language updates preserve the form");
  }

  click(app, 260, 305);
  expect(app.state().settings.language == Language::English, "select English");
  click(app, 260, 450);
  expect(app.state().settings.frameMode == FrameMode::Unlimited &&
             app.state().render.device().frameMode() == FrameMode::Unlimited,
         "apply frame mode immediately");
  click(app, 700, 450);
  expect(app.state().settings.frameMode == FrameMode::Fps120,
         "apply the second frame-rate option");
  scrollSettings(app, 13);
  click(app, 300, 300);
  click(app, 300, 536);
  expect(ViewerSettings::load(settingsFile).gameplayTheme ==
             app.state().themes.entries.at(1).id,
         "select theme from a scrollable popup");
  const auto activeDriver = app.state().render.driverName();
  click(app, 300, 450);
  click(app, 300, 610);
  expect(ViewerSettings::load(settingsFile).rendererBackend ==
                 Renderer::availableDrivers().front() &&
             app.state().render.driverName() == activeDriver,
         "save renderer for next restart");
  click(app, 960, 700);
  near(ViewerSettings::load(settingsFile).volume, .5, .001,
       "tapping the middle of the volume slider saves the value");
  test::fixtureState(app).settings.unlockedDecorations = {"fixture"};
  const auto selection = app.state().settings.librarySelection.songKey;
  click(app, 1740, 978);
  const auto reset = ViewerSettings::load(settingsFile);
  expect(reset.frameMode == ViewerSettings{}.frameMode &&
             reset.language == Language::English &&
             reset.gameplayTheme == defaultThemeId &&
             reset.rendererBackend == "auto" &&
             reset.librarySelection.songKey == selection &&
             reset.unlockedDecorations == std::vector<std::string>{"fixture"},
         "reset saves defaults and preserves profile");
  click(app, 145, 978);
  expect(app.stage() == Stage::Gameplay && app.state().tutorial.has_value(),
         "tutorial action reaches gameplay");
  app.setStage(Stage::Settings);
  app.runFor(0);
  expect(!app.state().tutorial && app.stage() == Stage::Settings,
         "settings remounts after tutorial");
  app.startTutorial(TutorialKind::Advanced);
  app.runFor(1.0);
  expect(app.stage() == Stage::Gameplay && app.state().tutorial.has_value() &&
             app.state().session.chart().level == 12,
         "advanced tutorial loads its own chart definition");
  app.setStage(Stage::Settings);
  app.runFor(0);
  test::fixtureState(app).settings.bgmVolume = .35f;
  test::fixtureState(app).settings.hitSoundVolume = .65f;
  app.applySettings(true);
  const auto transparency = app.state().settings.gameplayBackgroundTransparency;
  near(ViewerSettings::load(settingsFile).gameplayBackgroundTransparency,
       transparency, .001, "dragged setting persists");
  click(app, 1800, 89);
  expect(app.stage() == Stage::SongSelect,
         "native close button returns to library");
  app.runFor(.1);
  click(app, 1140, 660);
  expect(app.state().settings.gameOptions.mirror, "mouse toggles mirror");
  finger(app, SDL_EVENT_FINGER_DOWN, 1420, 660, SDL_GetTicksNS());
  finger(app, SDL_EVENT_FINGER_UP, 1420, 660, SDL_GetTicksNS());
  app.runFor(.1);
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.mirror &&
             saved.gameOptions.narrow == NarrowMode::Percent75,
         "mouse and touch changes save the selected game options");
  app.shutdown();
  App reopened;
  expect(test::initApp(reopened, settingsFile), "saved profile reopens");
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

  test::TempDirectory themeCopy;
  std::filesystem::copy_file(std::filesystem::path(DNX_THEME_FIXTURES) /
                                 "archive.zip",
                             themeCopy.path / "archive.zip");
  const auto themeSettingsFile = themeCopy.path / "settings.json";
  App themeApp;
  expect(test::initApp(themeApp, themeSettingsFile, StartupMode::Direct, {},
                       themeCopy.path),
         "settings with removable external theme");
  themeApp.setFrameMode(FrameMode::Fps60, false);
  themeApp.setStage(Stage::Settings);
  themeApp.runFor(0);
  test::fixtureState(themeApp).settings.gameplayTheme = "archive";
  themeApp.saveSettings();
  themeApp.runFor(0);
  expect(themeApp.state().settings.gameplayTheme == "archive" &&
             themeApp.state().themes.entries.size() == 2,
         "external theme is active before deletion");
  themeApp.requestDeleteTheme("archive");
  themeApp.runFor(0);
  click(themeApp, 1200, 620);
  themeApp.runFor(0);
  expect(themeApp.state().themes.entries.size() == 1 &&
             themeApp.state().settings.gameplayTheme == defaultThemeId &&
             ViewerSettings::load(themeSettingsFile).gameplayTheme ==
                 defaultThemeId &&
             !std::filesystem::exists(themeCopy.path / "archive.zip"),
         "deleting the active theme falls back to default and removes files");
  themeApp.shutdown();
  return 0;
}
