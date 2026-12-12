#include "app.h"
#include "dnx/platform.h"
#include <algorithm>
#include <imgui.h>

int testMain() {
  dnx::platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  const int song = sampleSong(app);
  auto start = [&] {
    expect(app.loadChartAt(song, 0), "pause sample loads");
    app.setStage(dnx::Stage::Gameplay);
    app.setPlayback(true);
    app.runFor(.1);
  };
  start();
  expect(!ImGui::GetCurrentContext(), "direct gameplay starts without ImGui");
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
  finger(app, SDL_EVENT_FINGER_DOWN, 350, 800, SDL_GetTicksNS());
  app.runFor(0);
  expect(app.input().active().empty() && app.input().events().empty(),
         "paused overlay owns the field");
  finger(app, SDL_EVENT_FINGER_UP, 350, 800, SDL_GetTicksNS());
  app.runFor(0);
  click(app, 960, 72, true);
  expect(!ImGui::GetCurrentContext() && app.input().active().empty(),
         "resume stays outside gameplay and ImGui");
  expect(app.state().session.playing() && app.state().audio.isPlaying(),
         "resume control restores gameplay and audio");
  // Finish the paused run using a deterministic end-of-audio snapshot.
  auto &session = app.state().session;
  const double end = app.state().audio.duration();
  session.step({app.input(),
                0,
                SDL_GetTicksNS(),
                true,
                dnx::game::AudioSnapshot{end, end, false},
                {}});
  app.runFor(0);
  const auto result = session.takeResult();
  expect(result && !result->recording.empty() && !ImGui::GetCurrentContext(),
         "a run with pause reaches the ending without a legacy frame");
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
