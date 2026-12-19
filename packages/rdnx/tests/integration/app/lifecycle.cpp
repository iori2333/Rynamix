#include <cmath>
#include <print>

#include <dnx/platform.h>
#include "app.h"

int testMain() {
  dnx::platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  test::waitStep(
      app, [&] { return app.state().audio.isPlaying(); },
      std::chrono::seconds(5), "song preview begins playing");
  auto notify = [&](bool suspend) {
    const std::array types = suspend
                                 ? std::array{SDL_EVENT_WINDOW_MINIMIZED,
                                              SDL_EVENT_WILL_ENTER_BACKGROUND}
                                 : std::array{SDL_EVENT_WINDOW_RESTORED,
                                              SDL_EVENT_DID_ENTER_FOREGROUND};
    for (const auto type : types) {
      SDL_Event event{};
      event.type = type;
      SDL_PushEvent(&event);
    }
    test::stepFrame(app, 0);
  };

  notify(true);
  expect(!app.state().audio.isPlaying(),
         "backgrounding pauses the song preview");
  notify(false);
  expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
         "foregrounding resumes the song preview");

  expect(app.loadChartAt(sampleSong(app), 0),
         "one gameplay lifecycle sample loads");
  app.setStage(dnx::Stage::Gameplay);
  app.setPlayback(true);
  test::stepFrame(app, 0);

  notify(true);
  const auto frozen = app.state().session.nowBars();
  test::stepFrame(app, .12);
  expect(!app.state().session.playing() && !app.state().audio.isPlaying() &&
             std::abs(app.state().session.nowBars() - frozen) < .0001,
         "backgrounding freezes gameplay and music together");

  notify(false);
  expect(!app.state().session.playing() && !app.state().audio.isPlaying(),
         "foregrounding leaves gameplay paused for the player");

  click(app, 960, 72, true);
  expect(app.state().session.playing() && app.state().audio.isPlaying(),
         "HUD resumes gameplay after a platform pause");

  app.shutdown();
  std::println("preview and gameplay lifecycle integration checks passed");
  return 0;
}
