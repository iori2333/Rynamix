#include "dnx/input.h"
#include "dnx/app.h"
#include "dnx/note_geometry.h"

#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>

namespace {

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

SDL_WindowID windowId(dnx::App &app) {
  return SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
}

SDL_Event mouseEvent(SDL_EventType type, float x, float y) {
  SDL_Event event{};
  event.type = type;
  event.button.which = 1;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.x = x;
  event.button.y = y;
  return event;
}

SDL_Event fingerEvent(SDL_EventType type, float x, float y) {
  SDL_Event event{};
  event.type = type;
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = 2;
  event.tfinger.x = x;
  event.tfinger.y = y;
  return event;
}

} // namespace

int main() try {
  const auto settingsFile =
      std::filesystem::temp_directory_path() /
      std::format("rdnx-input-{}.json",
                  std::chrono::steady_clock::now().time_since_epoch().count());
  dnx::App app;
  expect(app.init(dnx::ResourceId("packages/index.json"), settingsFile),
         "app initializes");

  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  SDL_SetWindowSize(window, 640, 360);
  app.runFor(.1);

  auto mouseDown = mouseEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 160, 180);
  mouseDown.button.windowID = windowId(app);
  SDL_PushEvent(&mouseDown);
  app.runFor(0);
  expect(app.input().active().size() == 1,
         "mouse input enters the shared pointer layer");
  expect(app.input().events().size() == 1,
         "mouse input creates one pointer event");
  expect(app.input().pressedInside(300, 340, 40, 40),
         "mouse input is converted to logical game coordinates");

  auto mouseUp = mouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, 160, 180);
  mouseUp.button.windowID = windowId(app);
  SDL_PushEvent(&mouseUp);
  app.runFor(0);
  expect(app.input().active().empty() &&
             app.input().releasedInside(300, 340, 40, 40),
         "mouse release is reported once");

  auto touchDown = fingerEvent(SDL_EVENT_FINGER_DOWN, .25, .5);
  touchDown.tfinger.windowID = windowId(app);
  SDL_PushEvent(&touchDown);
  auto syntheticTouchDown = mouseEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 160, 180);
  syntheticTouchDown.button.which = SDL_TOUCH_MOUSEID;
  syntheticTouchDown.button.windowID = windowId(app);
  SDL_PushEvent(&syntheticTouchDown);
  app.runFor(0);
  expect(app.input().active().size() == 1 &&
             app.input().activeInside(300, 340, 40, 40),
         "touch input enters the same logical pointer layer");
  expect(app.input().events().size() == 1,
         "SDL synthetic touch mouse events do not duplicate a touch");

  auto touchMove = fingerEvent(SDL_EVENT_FINGER_MOTION, .5, .5);
  touchMove.tfinger.windowID = windowId(app);
  auto syntheticTouchMove = mouseEvent(SDL_EVENT_MOUSE_MOTION, 320, 180);
  syntheticTouchMove.motion.which = SDL_TOUCH_MOUSEID;
  syntheticTouchMove.motion.windowID = windowId(app);
  SDL_PushEvent(&touchMove);
  SDL_PushEvent(&syntheticTouchMove);
  app.runFor(0);
  expect(app.input().active().size() == 1 &&
             app.input().activeInside(620, 340, 40, 40),
         "touch motion updates the logical pointer position");

  auto touchUp = fingerEvent(SDL_EVENT_FINGER_UP, .75, .5);
  touchUp.tfinger.windowID = windowId(app);
  auto syntheticTouchUp = mouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, 480, 180);
  syntheticTouchUp.button.which = SDL_TOUCH_MOUSEID;
  syntheticTouchUp.button.windowID = windowId(app);
  SDL_PushEvent(&touchUp);
  SDL_PushEvent(&syntheticTouchUp);
  app.runFor(0);
  expect(app.input().active().empty() &&
             app.input().releasedInside(940, 340, 40, 40),
         "touch release is reported once");

  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::Off;
  expect(app.loadSelectedChart(), "manual chart loads");
  const auto &note = app.state().chart.notes.front();
  expect(note.type == dnx::NoteType::Tap,
         "the default chart has a center tap for manual input");
  app.setStage(1);
  app.seekBars(note.time);
  app.state().playing = true;
  app.state().audio.play();

  const float worldX = dnx::noteStart(note, dnx::NoteSide::Center,
                                      app.state().layout.pianoWidth()) +
                       dnx::noteWidth(note, dnx::NoteSide::Center,
                                      app.state().layout.pianoWidth()) /
                           2;
  const float designX = worldX + 960.f;
  const float designY = 940.f;
  auto manualTap =
      fingerEvent(SDL_EVENT_FINGER_DOWN, designX / 1920.f, designY / 1080.f);
  manualTap.tfinger.windowID = windowId(app);
  SDL_PushEvent(&manualTap);
  app.runFor(0);
  expect(app.stage() == 1 && app.judgments().score().perfect == 1 &&
             app.judgments().track(dnx::NoteSide::Center).front().result ==
                 dnx::Judgment::Perfect,
         "manual touch input reaches the gameplay judgment system");

  auto manualRelease =
      fingerEvent(SDL_EVENT_FINGER_UP, designX / 1920.f, designY / 1080.f);
  manualRelease.tfinger.windowID = windowId(app);
  SDL_PushEvent(&manualRelease);
  app.runFor(0);

  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("pointer input conversion and touch deduplication passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "input: {}", error.what());
  return 1;
}
