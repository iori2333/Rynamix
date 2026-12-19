#include <print>

#include <dnx/app.h>
#include <dnx/game/geometry.h>
#include <dnx/input.h>
#include <dnx/platform.h>
#include "app.h"

namespace {

SDL_WindowID windowId(dnx::App &app) {
  return SDL_GetWindowID(app.state().render.window());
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

int testMain() {
  dnx::platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;

  auto *window = app.state().render.window();
  SDL_SetWindowSize(window, 640, 360);
  test::stepFrame(app, 0);

  auto mouseDown = mouseEvent(SDL_EVENT_MOUSE_BUTTON_DOWN, 160, 180);
  mouseDown.button.windowID = windowId(app);
  SDL_PushEvent(&mouseDown);
  app.runFor(0);
  expect(app.input().active().size() == 1,
         "mouse input enters the shared pointer layer");
  expect(app.input().events().size() == 1,
         "mouse input creates one pointer event");
  expect(app.input().pressedInside(450, 510, 60, 60),
         "mouse input is converted to logical game coordinates");

  auto mouseUp = mouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, 160, 180);
  mouseUp.button.windowID = windowId(app);
  SDL_PushEvent(&mouseUp);
  app.runFor(0);
  expect(app.input().active().empty() &&
             app.input().releasedInside(450, 510, 60, 60),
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
             app.input().activeInside(450, 510, 60, 60),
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
             app.input().activeInside(930, 510, 60, 60),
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
             app.input().releasedInside(1410, 510, 60, 60),
         "touch release is reported once");

  SDL_SetWindowAspectRatio(window, 0, 0);
  SDL_SetWindowSize(window, 1000, 450);
  app.runFor(0);
  touchDown.tfinger.x = .95f;
  SDL_PushEvent(&touchDown);
  app.runFor(0);
  expect(app.input().active().size() == 1 &&
             app.input().active().front().x > dnx::canvas::width,
         "touches in a widescreen black bar stay outside the gameplay canvas");
  auto cancel = touchDown;
  cancel.type = SDL_EVENT_FINGER_CANCELED;
  SDL_PushEvent(&cancel);
  app.runFor(0);
  expect(app.input().active().empty() && app.input().events().front().phase ==
                                             dnx::PointerFrame::Phase::Cancel,
         "canceled touches cannot remain held");
  SDL_SetWindowSize(window, 640, 360);
  app.runFor(0);

  auto options = app.state().settings.gameOptions;
  options.autoplay.mode = dnx::AutoMode::Off;
  app.setGameOptions(options);
  expect(app.loadSelectedChart(), "manual chart loads");
  test::fixtureState(app).audio.unload();
  const auto &note = app.state().session.chart().notes.front();
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(note.time);
  app.setPlayback(true);

  const float designX = dnx::noteStart(note, dnx::NoteSide::Center) +
                        dnx::noteWidth(note, dnx::NoteSide::Center) / 2;
  const float designY = dnx::game::field::pianoY;
  auto manualTap =
      fingerEvent(SDL_EVENT_FINGER_DOWN, designX / 1920.f, designY / 1080.f);
  manualTap.tfinger.windowID = windowId(app);
  auto manualRelease = manualTap;
  manualRelease.type = SDL_EVENT_FINGER_UP;
  manualRelease.tfinger.x = 0;
  auto pause = fingerEvent(SDL_EVENT_FINGER_DOWN, .5f, 72.f / 1080);
  pause.tfinger.windowID = windowId(app);
  pause.tfinger.fingerID = 3;
  SDL_PushEvent(&pause);
  SDL_PushEvent(&manualTap);
  SDL_PushEvent(&manualRelease);
  app.runFor(0);
  expect(app.input().active().empty() && app.stage() == dnx::Stage::Gameplay &&
             app.judgments().score().perfect == 1 &&
             app.judgments().track(dnx::NoteSide::Center).front().result ==
                 dnx::Judgment::Perfect,
         "a same-frame tap is judged at its press, not its release");

  expect(app.input().events().size() == 2 && app.input().active().empty(),
         "HUD capture excludes only the control finger");
  pause.type = SDL_EVENT_FINGER_UP;
  SDL_PushEvent(&pause);
  app.runFor(0);
  expect(!app.state().session.playing(),
         "a concurrent chart tap preserves the HUD gesture");
  app.shutdown();
  std::println("pointer input conversion and touch deduplication passed");
  return 0;
}
