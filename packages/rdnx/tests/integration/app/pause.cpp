#include <algorithm>

#include <dnx/platform.h>
#include "app.h"

int testMain() {
  dnx::platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  const int song = sampleSong(app);
  auto start = [&] {
    expect(app.loadChartAt(song, 0), "pause sample loads");
    app.setStage(dnx::Stage::Gameplay);
    app.setPlayback(true);
    test::stepFrame(app, 0);
  };

  start();
  finger(app, SDL_EVENT_FINGER_DOWN, 960, 72, SDL_GetTicksNS());
  app.runFor(0);
  expect(app.input().active().empty() && app.input().events().empty(),
         "HUD down excluded from recording");
  SDL_Event lost{};
  lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  SDL_PushEvent(&lost);
  finger(app, SDL_EVENT_FINGER_UP, 960, 72, SDL_GetTicksNS());
  app.runFor(0);
  expect(app.state().session.playing() && app.input().events().empty(),
         "focus loss cancels the HUD gesture");

  click(app, 960, 72);
  expect(!app.state().session.playing() && !app.state().audio.isPlaying(),
         "pause control stops gameplay and audio");
  for (int i = 0; i < 3; ++i) {
    test::stepFrame(app, .1);
  }

  finger(app, SDL_EVENT_FINGER_DOWN, 350, 800, SDL_GetTicksNS());
  app.runFor(0);
  expect(app.input().active().empty() && app.input().events().empty(),
         "paused overlay owns the field");
  finger(app, SDL_EVENT_FINGER_UP, 350, 800, SDL_GetTicksNS());
  app.runFor(0);
  click(app, 960, 72, true);
  expect(app.input().active().empty(),
         "resume does not inject a gameplay pointer");
  expect(!app.state().session.playing() && !app.state().audio.isPlaying(),
         "resume waits for the pause overlay fade-out");
  test::stepFrame(app, .1);
  expect(!app.state().session.playing() && !app.state().audio.isPlaying(),
         "gameplay stays paused while the pause overlay is fading out");
  for (int i = 0; i < 3; ++i) {
    test::stepFrame(app, .1);
  }
  expect(app.state().session.playing() && app.state().audio.isPlaying(),
         "resume control restores gameplay and audio after fade-out");

  // Finish the paused run using a deterministic end-of-audio snapshot.
  auto &session = test::fixtureState(app).session;
  const double end = app.state().audio.duration();
  session.step({app.input(),
                0,
                SDL_GetTicksNS(),
                true,
                dnx::game::AudioSnapshot{end, end, false},
                {}});
  app.runFor(0);
  const auto result = session.takeResult();
  expect(result && !result->recording.empty(),
         "a run with pause reaches the ending and produces a recording");
  expect(std::ranges::all_of(result->recording,
                             [](const auto &frame) {
                               return frame.events.empty() &&
                                      frame.active.empty();
                             }),
         "control touches never enter recorded events or active pointers");

  start();
  click(app, 960, 72);
  click(app, 822, 72);
  expect(app.stage() == dnx::Stage::SongSelect && app.state().audio.isLooping(),
         "pause exit restores song selection and preview");
  expect(app.input().active().empty() && app.input().events().empty(),
         "pause exit leaves no active gameplay touch in the menu");

  start();
  click(app, 960, 72);
  click(app, 1098, 72, true);
  const auto &score = app.judgments().score();
  expect(app.stage() == dnx::Stage::Gameplay &&
             !app.state().session.playing() && !app.state().audio.isPlaying() &&
             score.perfect + score.good + score.miss == 0,
         "pause retry resets the run into the silent lead-in");
  // Lead-in playback is covered by startup. Do not wait through it a second
  // time.
  app.shutdown();
  return 0;
}
