#include "app.h"
#include "dnx/platform.h"
#include <cmath>
#include <format>
#include <imgui_internal.h>
namespace {
constexpr float languageRowHeight = 150;

ImGuiWindow &scrollWindow(std::string_view name) {
  for (auto *window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active &&
        std::string_view(window->Name).find(name) != std::string_view::npos &&
        window->ScrollMax.y > 0) {
      return *window;
    }
  }
  throw std::runtime_error(std::format("Scrollable window '{}' missing", name));
}

void exerciseTouchUi(dnx::App &app) {
  app.runFor(.1);
  app.runFor(0);
  auto &songs = scrollWindow("/##songs");
  ImGui::SetScrollY(&songs, 0);
  app.runFor(0);
  const auto song = app.state().settings.librarySelection.songKey;
  auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 780, now - 61 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 300, 702, now - 41 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 300, 618, now - 21 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 300, 618, now);
  app.runFor(0);
  const auto onRelease = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y > onRelease,
         "the song list keeps scrolling after a finger fling");
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 618, now);
  finger(app, SDL_EVENT_FINGER_UP, 300, 618, now);
  app.runFor(0);
  const auto stopped = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y == stopped &&
             app.state().settings.librarySelection.songKey == song,
         "a swipe or a tap to stop inertia never selects a song");

  app.setStage(dnx::Stage::Settings);
  // ImGui computes the scroll range from the previous frame.
  app.runFor(0);
  app.runFor(0);
  auto &settings = scrollWindow("/##settingsOptions");
  const float percent = app.state().settings.gameplayBackgroundTransparency;
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 450, 504 + languageRowHeight,
         now - 60 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 472.5f, 315 + languageRowHeight,
         now - 30 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 472.5f, 315 + languageRowHeight, now);
  app.runFor(.06);
  expect(settings.Scroll.y > 0 &&
             app.state().settings.gameplayBackgroundTransparency == percent,
         "a vertical swipe starting on a slider scrolls without editing it");

  app.touchUi().cancel();
  ImGui::SetScrollY(&settings, 0);
  app.runFor(.06);
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 450, 504 + languageRowHeight, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 1275, 514.5f + languageRowHeight,
         now + 20 * SDL_NS_PER_MS);
  app.runFor(.06);
  finger(app, SDL_EVENT_FINGER_UP, 1275, 514.5f + languageRowHeight,
         SDL_GetTicksNS());
  app.runFor(.06);
  expect(settings.Scroll.y == 0 &&
             app.state().settings.gameplayBackgroundTransparency != percent,
         "a horizontal slider drag edits its value without scrolling");
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  const auto &settingsFile = fixture.settingsFile;
  using namespace dnx;
  exerciseTouchUi(app);
  app.state().settings.bgmVolume = .35f;
  app.state().settings.hitSoundVolume = .65f;
  app.applySettings(true);
  const auto transparency = app.state().settings.gameplayBackgroundTransparency;
  near(ViewerSettings::load(settingsFile).gameplayBackgroundTransparency,
       transparency, .001, "dragged setting persists");
  app.setStage(Stage::SongSelect);
  app.runFor(.1);
  click(app, 1140, 631.5f);
  click(app, 1420.5f, 631.5f, true);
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
  return 0;
}
