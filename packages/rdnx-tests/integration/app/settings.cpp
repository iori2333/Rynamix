#include "scenarios.h"
#include <cmath>
#include <format>
#include <imgui_internal.h>
namespace {
constexpr float languageRowHeight = 100;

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
  finger(app, SDL_EVENT_FINGER_DOWN, 200, 520, now - 61 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 200, 468, now - 41 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 200, 412, now - 21 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 200, 412, now);
  app.runFor(0);
  const auto onRelease = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y > onRelease,
         "the song list keeps scrolling after a finger fling");
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 200, 412, now);
  finger(app, SDL_EVENT_FINGER_UP, 200, 412, now);
  app.runFor(0);
  const auto stopped = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y == stopped &&
             app.state().settings.librarySelection.songKey == song,
         "a swipe or a tap to stop inertia never selects a song");

  app.setStage(dnx::Stage::Settings);
  app.runFor(.08);
  auto &settings = scrollWindow("/##settingsOptions");
  const float percent = app.state().settings.gameplayBackgroundTransparency;
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 336 + languageRowHeight,
         now - 60 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 315, 210 + languageRowHeight,
         now - 30 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 315, 210 + languageRowHeight, now);
  app.runFor(.06);
  expect(settings.Scroll.y > 0 &&
             app.state().settings.gameplayBackgroundTransparency == percent,
         "a vertical swipe starting on a slider scrolls without editing it");

  app.touchUi().cancel();
  ImGui::SetScrollY(&settings, 0);
  app.runFor(.06);
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 336 + languageRowHeight, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 850, 343 + languageRowHeight,
         now + 20 * SDL_NS_PER_MS);
  app.runFor(.06);
  finger(app, SDL_EVENT_FINGER_UP, 850, 343 + languageRowHeight,
         SDL_GetTicksNS());
  app.runFor(.06);
  expect(settings.Scroll.y == 0 &&
             app.state().settings.gameplayBackgroundTransparency != percent,
         "a horizontal slider drag edits its value without scrolling");
}
} // namespace

void runSettings(dnx::App &app, const std::filesystem::path &settingsFile) {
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
  click(app, 760, 421);
  click(app, 947, 421, true);
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.mirror &&
             saved.gameOptions.narrow == NarrowMode::Percent75,
         "mouse and touch changes save the selected game options");
  app.shutdown();
  App reopened;
  expect(reopened.init(ResourceId("packages/index.json"), settingsFile,
                       settingsFile.parent_path() / "music"),
         "saved profile reopens");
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
}
