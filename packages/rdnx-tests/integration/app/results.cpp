#include "dnx/gameplay_ending.h"
#include "dnx/stage_results.h"
#include "scenarios.h"
#include <cmath>
#include <print>

void runResultsAudio(dnx::App &app, const std::filesystem::path &settingsFile) {
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::FullAuto;
  expect(app.loadChartAt(sampleSong(app), 0), "results sample chart loads");
  app.setStage(dnx::Stage::Gameplay);
  const double fullDuration = app.state().audio.duration();
  app.seekBars(app.state().chart.lastNoteTime() + app.state().windows.miss +
               .01);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.3);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing,
         "full combo enters an ending animation before results");
  expect(!app.state().audio.isLooping() &&
             std::abs(app.state().audio.duration() - fullDuration) < .001,
         "success animation keeps the song track until completion");
  expect(app.state().audio.isPlaying(),
         "success banner begins on the final judgment before the song ends");
  app.runFor(dnx::GameplayEnding::successDuration + .1);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().audio.isPlaying(),
         "completed banner waits while the song continues");
  app.state().audio.seek(fullDuration - .08);
  app.runFor(1.2);
  expect(app.stage() == dnx::Stage::Results && !app.state().playing,
         "success animation completes into results");
  const auto finalScore = app.results().score();
  expect(
      finalScore.total > 0 && finalScore.perfect == finalScore.total &&
          finalScore.miss == 0,
      "result preserves complete FULL AUTO judgments including hold releases");
  expect(finalScore.value() == 1000000 && finalScore.grade() == dnx::Grade::O,
         "result score and original O rank use the scoring rules");
  expect(app.state().audio.isLooping() && app.state().audio.isPlaying() &&
             app.state().audio.duration() < fullDuration,
         "results starts the looping original result BGM");
  app.runFor(.05);
  expect(app.results().score().value() == finalScore.value(),
         "result BGM does not advance the completed score");
  click(app, 900, 650, true);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing &&
             !app.state().audio.isPlaying() && !app.state().audio.isLooping(),
         "result retry returns to the silent lead-in");
  waitForGameplayPlayback(app);
  expect(app.state().playing && app.state().audio.isPlaying(),
         "result retry starts the full song after the lead-in");
  expect(std::abs(app.state().audio.duration() - fullDuration) < .001 &&
             app.state().audio.position() < 1,
         "retry replaces result BGM with full song audio");
  app.shutdown();
  std::println("interface checks passed");
}
