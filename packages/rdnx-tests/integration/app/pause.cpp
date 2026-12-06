#include "scenarios.h"

void runPause(dnx::App &app, const std::filesystem::path &) {
  const int song = sampleSong(app);
  auto start = [&] {
    expect(app.loadChartAt(song, 0), "pause sample loads");
    app.setStage(dnx::Stage::Gameplay);
    app.state().playing = true;
    app.state().audio.play();
    app.runFor(.1);
  };
  start();
  click(app, 640, 48);
  expect(!app.state().playing && !app.state().audio.isPlaying(),
         "pause control stops gameplay and audio");
  click(app, 640, 48, true);
  expect(app.state().playing && app.state().audio.isPlaying(),
         "resume control restores gameplay and audio");
  click(app, 640, 48);
  click(app, 548, 48);
  expect(app.stage() == dnx::Stage::SongSelect && app.state().audio.isLooping(),
         "pause exit restores song selection and preview");
  start();
  click(app, 640, 48);
  click(app, 732, 48, true);
  const auto &score = app.judgments().score();
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing &&
             !app.state().audio.isPlaying() &&
             score.perfect + score.good + score.miss == 0,
         "pause retry resets the run into the silent lead-in");
  // Lead-in playback is covered by startup. Do not wait through it a second
  // time.
  app.shutdown();
}
