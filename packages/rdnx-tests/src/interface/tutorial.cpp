#include "scenarios.h"
#include <cmath>
#include <print>

void runTutorial(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  auto &state = app.state();
  const auto songCount = state.library.songs.size();
  for (const auto &song : state.library.songs) {
    expect(song.id != "_song_tutorial",
           "the tutorial is outside the song list");
    for (const auto &chart : song.charts) {
      expect(chart.mapId != "_map_tutorial",
             "the tutorial is not listed as a selectable difficulty");
    }
  }
  app.setFrameMode(FrameMode::Fps60, false);
  expect(app.loadChartAt(sampleSong(app), 0), "the previous selection loads");
  app.setStage(0);
  auto &options = state.settings.gameOptions;
  options.autoplay.mode = AutoMode::Test;
  options.autoplay.testWeights = {0, 0, 100};
  options.bleed = true;
  options.mirror = true;
  options.narrow = NarrowMode::Percent50;
  const nlohmann::json savedOptions = options;
  const nlohmann::json savedSelection = state.settings.librarySelection;
  state.settings.gameplayBackgroundTransparency = 0;
  state.playbackRate = 1.25;
  app.openSettings();
  app.runFor(.1);

  const char *output = SDL_getenv("RDNX_TEST_SHOTS");
  const auto shots =
      output ? std::filesystem::path(output) : settingsFile.parent_path();
  std::filesystem::create_directories(shots);
  const auto settingsShot = shots / "tutorial-settings.png";
  const auto gameplayShot = shots / "tutorial-gameplay.png";
  expect(app.screenshot(settingsShot.string(), 1), "settings capture succeeds");
  // This footer button stays outside the settings scroll area.
  click(app, 140, 654, true);
  expect(app.stage() == 1 && state.tutorial && state.playing,
         "the settings touch button starts the tutorial");
  expect(state.chart.mapId == "_map_tutorial" &&
             state.chart.notes.size() == 68 &&
             state.chart.notesLeft.size() == 32 &&
             state.chart.notesRight.size() == 8,
         "all three original tutorial tracks load");
  expect(state.chart.notes.front().position == 3.5f &&
             state.chart.notes.front().width == 1.f &&
             state.chart.leftRegion == RegionType::Mixer &&
             state.chart.rightRegion == RegionType::Pad,
         "the tutorial ignores Mirror and Narrow without changing its notes");
  expect(std::abs(state.audio.duration() - 71.262) < .01 &&
             !state.audio.isLooping() && state.playbackRate == 1,
         "tutorial6 plays once at its original speed");
  expect(std::abs(audioSeconds(5, state.chart) - 10.49324) < .002 &&
             std::abs(audioSeconds(24, state.chart) - 50.14494) < .002,
         "the first and later tutorial taps align with tutorial6 transients");
  expect(app.screenshot(gameplayShot.string(), 1), "tutorial capture succeeds");
  for (const auto point :
       {SDL_Point{320, 180}, SDL_Point{640, 180}, SDL_Point{960, 180}}) {
    const SDL_Rect area{point.x, point.y, 1, 1};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(state.render.handle(), &area), SDL_DestroySurface);
    SDL_Color pixel;
    expect(SDL_ReadSurfacePixel(surface.get(), 0, 0, &pixel.r, &pixel.g,
                                &pixel.b, &pixel.a),
           "tutorial background pixels can be read");
    expect(pixel.r == 0 && pixel.g == 0 && pixel.b == 0,
           "the tutorial background stays black with background opacity off");
  }
  app.previewResult(DevelopmentResult::Failed, true);
  expect(app.stage() == 1 && state.tutorial && !state.developmentResult,
         "development result shortcuts cannot open tutorial results");
  app.seekBars(state.chart.lastNoteTime() + .5);
  app.runFor(.15);
  expect(app.stage() == 1 && state.playing &&
             !state.audio.isFailureSoundPlaying(),
         "the tutorial completes its exercises without TEST, Bleed or an "
         "ending banner interrupting the music outro");
  click(app, 640, 48);
  click(app, 732, 48, true);
  expect(app.stage() == 1 && state.tutorial && state.playing &&
             state.chart.mapId == "_map_tutorial" && state.audio.position() < 1,
         "tutorial retry restarts the tutorial instead of the selected song");
  click(app, 640, 48);
  click(app, 548, 48, true);
  expect(app.stage() == 2 && !state.tutorial && !state.chartLoaded &&
             state.audio.isPlaying() && state.audio.isLooping(),
         "the tutorial pause back button returns directly to settings");
  expect(nlohmann::json(options) == savedOptions &&
             nlohmann::json(state.settings.librarySelection) ==
                 savedSelection &&
             state.playbackRate == 1.25,
         "leaving the tutorial restores selection and speed, preserving "
         "game options");

  auto settle = [&] {
    for (int i = 0; i < 4 && app.transitioning(); ++i) {
      app.runFor(SceneTransition::inDuration + .25);
    }
    expect(!app.transitioning(), "the tutorial transition finishes");
  };
  app.startTutorial();
  app.runFor(1.1);
  settle();
  expect(state.tutorial && app.stage() == 1, "the tutorial can be replayed");
  app.seekBars(chartBars(state.audio.duration() - .15, state.chart));
  app.runFor(1.3);
  expect(app.stage() == 2 && !state.tutorial && state.audio.isLooping() &&
             state.library.songs.size() == songCount,
         "music completion returns to settings without results or a new "
         "library entry");
  settle();
  app.startTutorial();
  app.runFor(1.1);
  settle();
  SDL_Event escape{};
  escape.type = SDL_EVENT_KEY_DOWN;
  escape.key.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(state.render.handle()));
  escape.key.key = SDLK_ESCAPE;
  escape.key.down = true;
  SDL_PushEvent(&escape);
  app.runFor(.05);
  escape.type = SDL_EVENT_KEY_UP;
  escape.key.down = false;
  SDL_PushEvent(&escape);
  settle();
  expect(app.stage() == 2 && !state.tutorial && !state.playing,
         "Escape exits the tutorial to settings");
  expect(nlohmann::json(options) == savedOptions &&
             nlohmann::json(state.settings.librarySelection) == savedSelection,
         "repeated tutorial sessions preserve the user's settings");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  if (!output) {
    std::filesystem::remove(settingsShot);
    std::filesystem::remove(gameplayShot);
  }
  std::println("tutorial entry, black background, music, retry and direct "
               "settings return checks passed");
}
