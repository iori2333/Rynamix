#include <algorithm>

#include <dnx/stage_startup.h>
#include "app.h"

bool dnx::AppTestAccess::startupDialogOpen(const App &app) {
  return app.startup_ && app.startup_->dialogOpen();
}

bool test::initApp(dnx::App &app, const std::filesystem::path &settings,
                   dnx::StartupMode mode, const std::filesystem::path &music,
                   const std::filesystem::path &themes) {
  mountAssets();
  const auto profile = settings.parent_path();
  return app.init(mode, catalog, settings,
                  music.empty() ? profile / "music" : music,
                  themes.empty() ? profile / "themes" : themes);
}

int sampleSong(dnx::App &app) {
  const auto &songs = app.state().library.songs;
  const auto sample = std::ranges::find_if(
      songs, [](const auto &song) { return !song.charts.empty(); });
  expect(sample != songs.end(), "packaged content contains a playable song");
  return static_cast<int>(sample - songs.begin());
}

void click(dnx::App &app, float x, float y, bool touch, Uint8 button) {
  if (app.transitioning()) {
    test::waitTransition(app);
  }

  const bool gameplayTouch = touch && app.stage() == dnx::Stage::Gameplay;

  if (gameplayTouch) {
    finger(app, SDL_EVENT_FINGER_DOWN, x, y, SDL_GetTicksNS());
    test::stepFrame(app, 0);
    finger(app, SDL_EVENT_FINGER_UP, x, y, SDL_GetTicksNS());
  } else {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = SDL_GetWindowID(app.state().render.window());
    event.motion.which = touch ? SDL_TOUCH_MOUSEID : 0;
    event.motion.x = x;
    event.motion.y = y;
    SDL_PushEvent(&event);
    event = {};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.windowID = SDL_GetWindowID(app.state().render.window());
    event.button.which = touch ? SDL_TOUCH_MOUSEID : 0;
    event.button.button = button;
    event.button.x = x;
    event.button.y = y;
    event.button.down = true;
    SDL_PushEvent(&event);
    test::stepFrame(app, 0);
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;
    SDL_PushEvent(&event);
  }

  test::stepFrame(app, 0);

  if (app.transitioning()) {
    test::waitTransition(app);
  }
}

void finger(dnx::App &app, SDL_EventType type, float x, float y,
            Uint64 timestamp) {
  auto *window = app.state().render.window();
  int width = 0, height = 0;
  expect(SDL_GetWindowSize(window, &width, &height) && width > 0 && height > 0,
         "the window is available for finger input");
  SDL_Event event{};
  event.type = type;
  event.tfinger.timestamp = timestamp;
  event.tfinger.windowID = SDL_GetWindowID(window);
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = 2;
  event.tfinger.x = x / width;
  event.tfinger.y = y / height;
  SDL_PushEvent(&event);
}
