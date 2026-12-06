#include "scenarios.h"
#include <cmath>
#include <print>

void runPause(dnx::App &app, const std::filesystem::path &settingsFile) {
  expect(app.loadChartAt(sampleSong(app), 0), "pause sample loads");
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  app.setStage(dnx::Stage::Gameplay);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.1);
  click(app, 640, 48);
  expect(!app.state().playing, "pause button pauses playback");
  const double paused = app.state().audio.position();
  click(app, 640, 400, true);
  expect(!app.state().playing &&
             std::abs(app.state().audio.position() - paused) < .001,
         "playfield touch cannot resume paused playback");
  click(app, 640, 48, true);
  expect(app.state().playing, "center button resumes playback");
  click(app, 640, 48);
  click(app, 732, 48, true);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing &&
             !app.state().audio.isPlaying(),
         "retry from pause shows the lead-in again");
  waitForGameplayPlayback(app);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().playing &&
             app.state().audio.position() < 1,
         "right pause control restarts the chart with touch");
  click(app, 640, 48);
  click(app, 548, 48);
  expect(app.stage() == dnx::Stage::SongSelect &&
             app.state().audio.isPlaying() && app.state().audio.isLooping(),
         "left pause control returns to the selection preview");
  app.shutdown();
  std::println("pause, resume, retry and selection return checks passed");
  return;
}
