#include "app.h"
#include <algorithm>
int sampleSong(dnx::App &app) {
  const auto &songs = app.state().library.songs;
  const auto sample =
      std::ranges::find(songs, "_song_hemisphere", &dnx::SongEntry::id);
  expect(sample != songs.end(),
         "Hemisphere exists in the built-in music package");
  return static_cast<int>(sample - songs.begin());
}
void click(dnx::App &app, float x, float y, bool touch, Uint8 button) {
  if (app.transitioning()) {
    test::waitFor(
        app, [&] { return !app.transitioning(); }, std::chrono::seconds(5),
        "scene transition releases the next input");
  }
  // Gameplay controls and decoration panels animate after release. Keep their
  // settling interval; ordinary menu controls only need input/render frames.
  const bool animatedControl = app.stage() == dnx::Stage::Gameplay ||
                               app.stage() == dnx::Stage::Decorations;
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  event.motion.which = touch ? SDL_TOUCH_MOUSEID : 0;
  event.motion.x = x;
  event.motion.y = y;
  SDL_PushEvent(&event);
  event = {};
  event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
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
  app.runFor(animatedControl ? .45 : .25);
  if (app.transitioning()) {
    test::waitFor(
        app, [&] { return !app.transitioning(); }, std::chrono::seconds(5),
        "scene transition releases the next input");
  }
}
void waitForGameplayPlayback(dnx::App &app) {
  test::waitFor(
      app, [&] { return app.state().playing; }, std::chrono::seconds(5),
      "gameplay starts after the lead-in");
}

void finger(dnx::App &app, SDL_EventType type, float x, float y,
            Uint64 timestamp) {
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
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
