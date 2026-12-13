#include <algorithm>

#include "app.h"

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
    test::waitFor(
        app, [&] { return !app.transitioning(); }, std::chrono::seconds(5),
        "scene transition releases the next input");
  }

  // Gameplay controls animate after release. Keep their
  // settling interval; ordinary menu controls only need input/render frames.
  const bool animatedControl = app.stage() == dnx::Stage::Gameplay;

  if (touch && animatedControl) {
    finger(app, SDL_EVENT_FINGER_DOWN, x, y, SDL_GetTicksNS());
    app.runFor(.12);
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
    app.runFor(.12);
    event.type = SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.down = false;
    SDL_PushEvent(&event);
  }

  app.runFor(animatedControl ? .45 : .25);

  if (app.transitioning()) {
    test::waitFor(
        app, [&] { return !app.transitioning(); }, std::chrono::seconds(5),
        "scene transition releases the next input");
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
