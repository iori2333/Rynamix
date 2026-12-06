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
  app.setStage(dnx::Stage::SongSelect);
  auto &options = state.settings.gameOptions;
  options.autoplay.mode = AutoMode::Off;
  options.bleed = true;
  options.mirror = true;
  options.narrow = NarrowMode::Percent50;
  const nlohmann::json savedOptions = options;
  const nlohmann::json savedSelection = state.settings.librarySelection;
  state.settings.gameplayBackgroundTransparency = 0;
  state.playbackRate = 1.25;
  app.openSettings();
  app.runFor(.1);

  // This footer button stays outside the settings scroll area.
  click(app, 140, 654, true);
  waitForGameplayPlayback(app);
  expect(app.stage() == dnx::Stage::Gameplay && state.tutorial && state.playing,
         "the settings touch button starts the tutorial");
  const auto source = loadChart(gameAssets / "data/tutorial.json");
  expect(state.chart.mapId == source.mapId && !state.chart.notes.empty() &&
             state.chart.notes.front().position ==
                 source.notes.front().position &&
             state.chart.notes.front().width == source.notes.front().width,
         "tutorial loading bypasses the user's Mirror and Narrow modifiers");
  expect(state.audio.duration() > 0 && !state.audio.isLooping() &&
             state.playbackRate == 1,
         "tutorial playback has audio and overrides the user's playback speed");
  app.seekBars(state.chart.lastNoteTime() + .5);
  app.runFor(.15);
  expect(app.stage() == dnx::Stage::Gameplay && state.playing &&
             !state.audio.isFailureSoundPlaying(),
         "the tutorial completes its exercises without AUTO, Bleed or an "
         "ending banner interrupting the music outro");
  click(app, 640, 48);
  click(app, 732, 48, true);
  waitForGameplayPlayback(app);
  expect(app.stage() == dnx::Stage::Gameplay && state.tutorial &&
             state.playing && state.chart.mapId == "_map_tutorial" &&
             state.audio.position() < 1,
         "tutorial retry restarts the tutorial instead of the selected song");
  click(app, 640, 48);
  click(app, 548, 48, true);
  expect(app.stage() == dnx::Stage::Settings && !state.tutorial &&
             !state.chartLoaded && state.audio.isPlaying() &&
             state.audio.isLooping(),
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
  waitForGameplayPlayback(app);
  expect(state.tutorial && app.stage() == dnx::Stage::Gameplay,
         "the tutorial can be replayed");
  app.seekBars(chartBars(state.audio.duration() - .15, state.chart));
  app.runFor(1.3);
  expect(app.stage() == dnx::Stage::Settings && !state.tutorial &&
             state.audio.isLooping() && state.library.songs.size() == songCount,
         "music completion returns to settings without results or a new "
         "library entry");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("tutorial entry, option isolation, music, retry and direct "
               "settings return checks passed");
}
