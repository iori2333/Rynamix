#include "dnx/input.h"
#include "app.h"
#include "dnx/app.h"
#include "dnx/game/note_geometry.h"
#include "dnx/platform.h"
#include "session_access.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <print>
#include <stdexcept>

namespace {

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

int testMain() {
  dnx::platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;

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
                                             dnx::PointerInput::Phase::Cancel,
         "canceled touches cannot remain held");
  SDL_SetWindowSize(window, 640, 360);
  app.runFor(0);

  auto &options = app.state().settings.gameOptions;
  options.autoplay.mode = dnx::AutoMode::Off;
  expect(app.loadSelectedChart(), "manual chart loads");
  auto &inputChart = SessionTestAccess::chart(app.state().session);
  inputChart.barPerMin = 60;
  inputChart.timeOffset = 0;
  inputChart.notes = {{dnx::NoteId{0}, dnx::NoteType::Tap, 1, 2, 1}};
  inputChart.notesLeft.clear();
  inputChart.notesRight.clear();
  inputChart.leftRegion = inputChart.rightRegion = dnx::RegionType::None;
  const auto &note = inputChart.notes.front();
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(note.time);
  app.setPlayback(true);

  const float designX = dnx::noteStart(note, dnx::NoteSide::Center,
                                       app.state().layout.pianoWidth()) +
                        dnx::noteWidth(note, dnx::NoteSide::Center,
                                       app.state().layout.pianoWidth()) /
                            2;
  const float designY = 940.f;
  auto manualTap =
      fingerEvent(SDL_EVENT_FINGER_DOWN, designX / 1920.f, designY / 1080.f);
  manualTap.tfinger.windowID = windowId(app);
  auto manualRelease = manualTap;
  manualRelease.type = SDL_EVENT_FINGER_UP;
  manualRelease.tfinger.x = 0;
  SDL_PushEvent(&manualTap);
  SDL_PushEvent(&manualRelease);
  app.runFor(0);
  expect(app.input().active().empty() && app.stage() == dnx::Stage::Gameplay &&
             app.judgments().score().perfect == 1 &&
             app.judgments().track(dnx::NoteSide::Center).front().result ==
                 dnx::Judgment::Perfect,
         "a same-frame tap is judged at its press, not its release");

  auto &state = app.state();
  state.audio.unload();
  state.settings.gameOptions.autoplay.mode = dnx::AutoMode::LeftRightAuto;
  inputChart.timeOffset = 0;
  inputChart.barPerMin = 60;
  inputChart.leftRegion = dnx::RegionType::Mixer;
  inputChart.rightRegion = dnx::RegionType::Pad;
  inputChart.notes = {{dnx::NoteId{1}, dnx::NoteType::Tap, .75f, 2, 1},
                      {dnx::NoteId{2}, dnx::NoteType::Tap, .8f, 2, 1},
                      {dnx::NoteId{3}, dnx::NoteType::Tap, .925f, 2, 1}};
  inputChart.notesLeft = {{dnx::NoteId{4}, dnx::NoteType::Chain, .79f, 2, 1}};
  inputChart.notesRight = {{dnx::NoteId{5}, dnx::NoteType::Tap, .8f, 2, 1}};
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(.8);
  state.session.setPlaying(true);
  manualTap.tfinger.x = .5f;
  manualRelease.tfinger.x = .5f;
  const auto now = SDL_GetTicksNS();
  manualTap.common.timestamp = now - 50 * SDL_NS_PER_MS;
  manualRelease.common.timestamp = now - 40 * SDL_NS_PER_MS;
  SDL_PushEvent(&manualTap);
  SDL_PushEvent(&manualRelease);
  manualTap.common.timestamp = now;
  manualRelease.common.timestamp = now;
  SDL_PushEvent(&manualTap);
  SDL_PushEvent(&manualRelease);
  app.runFor(0);
  const auto &run = app.judgments();
  expect(run.track(dnx::NoteSide::Center)[0].result == dnx::Judgment::Perfect &&
             run.track(dnx::NoteSide::Center)[1].result ==
                 dnx::Judgment::Perfect &&
             !run.track(dnx::NoteSide::Center)[2].result,
         "distinct touch samples in one render frame hit distinct notes "
         "without consuming a later overlapping note");
  expect(run.track(dnx::NoteSide::Left)[0].result == dnx::Judgment::Perfect &&
             run.track(dnx::NoteSide::Right)[0].result ==
                 dnx::Judgment::Perfect,
         "manual input preserves both pending side Auto judgments");

  auto tapAt = [&](double bars) {
    SessionTestAccess::setBars(state.session, bars);
    manualTap.common.timestamp = SDL_GetTicksNS();
    manualRelease.common.timestamp = manualTap.common.timestamp;
    expect(SDL_PushEvent(&manualTap) && SDL_PushEvent(&manualRelease),
           "queue a repeated Tap");
    app.runFor(0);
  };
  const float tapInterval =
      (state.session.windows().perfect + state.session.windows().good) / 2;
  inputChart.notes = {
      {dnx::NoteId{1}, dnx::NoteType::Tap, 1, 2, 1},
      {dnx::NoteId{2}, dnx::NoteType::Tap, 1 + tapInterval, 2, 1}};
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(1);
  state.session.setPlaying(true);
  tapAt(1 + (state.session.windows().perfect + tapInterval) / 2);
  const auto orderedTaps = run.track(dnx::NoteSide::Center);
  expect(orderedTaps[0].result == dnx::Judgment::Good && !orderedTaps[1].result,
         "an older playable Tap takes priority over a closer Tap");
  tapAt(1 + tapInterval);
  expect(orderedTaps[1].result == dnx::Judgment::Perfect,
         "a second press hits the next Tap after recovering the older one");

  const float earlyMiss =
      (state.session.windows().good + state.session.windows().miss) / 2;
  inputChart.notes = {
      {dnx::NoteId{1}, dnx::NoteType::Tap, 1, 2, 1},
      {dnx::NoteId{2}, dnx::NoteType::Tap, 1 + earlyMiss, 2, 1},
      {dnx::NoteId{3}, dnx::NoteType::Tap, 1 + earlyMiss, 2.1f, 1},
      {dnx::NoteId{4}, dnx::NoteType::Tap, 1 + 2 * earlyMiss, 2, 1}};
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(1 - earlyMiss);
  state.session.setPlaying(true);
  tapAt(1 - earlyMiss);
  const auto drift = run.track(dnx::NoteSide::Center);
  expect(drift[0].result == dnx::Judgment::Miss && drift[0].time < 1,
         "an unambiguous early Tap still records a Miss immediately");
  tapAt(1);
  expect(!drift[1].result && !drift[2].result,
         "an on-time press at the missed Tap cannot consume the next group");
  tapAt(1 + earlyMiss);
  expect(drift[1].result == dnx::Judgment::Perfect &&
             drift[2].result == dnx::Judgment::Perfect && !drift[3].result,
         "the next press still hits both same-time Taps without drifting");
  tapAt(1 + 2 * earlyMiss);
  expect(drift[3].result == dnx::Judgment::Perfect,
         "the following group is still playable");

  state.settings.gameOptions.autoplay.mode = dnx::AutoMode::Off;
  inputChart.notes.clear();
  inputChart.leftRegion = dnx::RegionType::None;
  inputChart.notesLeft.clear();
  inputChart.notesRight = {
      {dnx::NoteId{8}, dnx::NoteType::Hold, 1, .5f, 4, dnx::NoteId{9}},
      {dnx::NoteId{9}, dnx::NoteType::Sub, 1, .5f, 4},
      {dnx::NoteId{6}, dnx::NoteType::Tap, 1, .5f, 4},
      {dnx::NoteId{7}, dnx::NoteType::Tap, 1, .5f, 4}};
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(.99);
  state.session.setPlaying(true);
  manualTap.tfinger.x = .9f;
  manualTap.tfinger.y = .5f;
  manualTap.common.timestamp = 0;
  manualRelease = manualTap;
  manualRelease.type = SDL_EVENT_FINGER_UP;
  SDL_PushEvent(&manualTap);
  SDL_PushEvent(&manualRelease);
  app.runFor(0);
  expect(run.score().perfect == 4 && run.score().miss == 0,
         "a side Pad press can hit a Hold and two Taps with the same timing "
         "and hit area, including a zero-length Hold tail");

  inputChart.notesRight[1].time = 2;
  std::ranges::stable_sort(inputChart.notesRight, {}, &dnx::Note::time);
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(.99);
  state.session.setPlaying(true);
  manualTap.common.timestamp = 0;
  manualRelease.common.timestamp = 0;
  SDL_PushEvent(&manualTap);
  SDL_PushEvent(&manualRelease);
  app.runFor(0);
  const auto pad = run.track(dnx::NoteSide::Right);
  expect(pad[0].result == dnx::Judgment::Perfect &&
             pad[1].result == dnx::Judgment::Perfect &&
             pad[2].result == dnx::Judgment::Perfect && !pad[3].result,
         "a simultaneous Tap and Hold head can hit while the later Hold "
         "tail is still pending after the finger lifts");

  using dnx::Judgment;
  using dnx::NoteSide;
  using dnx::NoteType;
  constexpr float overlapX = 1610;
  constexpr float overlapY = 840;
  const float bottomPosition =
      dnx::pianoTouchRectX(overlapX, state.layout.pianoWidth());
  const float padPosition = dnx::sideTouchRectX(overlapY);
  auto press = [&](SDL_FingerID id, float y, Uint64 time) {
    auto down = fingerEvent(SDL_EVENT_FINGER_DOWN, overlapX / 1920, y / 1080);
    down.tfinger.windowID = windowId(app);
    down.tfinger.fingerID = id;
    down.common.timestamp = time;
    auto up = down;
    up.type = SDL_EVENT_FINGER_UP;
    expect(SDL_PushEvent(&down) && SDL_PushEvent(&up), "queue an overlap tap");
  };
  auto startOverlap = [&](float bottomTime, float padTime, double bars) {
    inputChart.notes = {
        {dnx::NoteId{10}, NoteType::Tap, bottomTime, bottomPosition, .6f}};
    inputChart.notesRight = {
        {dnx::NoteId{11}, NoteType::Tap, padTime, padPosition, .6f}};
    app.setStage(dnx::Stage::Gameplay);
    app.seekBars(bars);
    state.session.setPlaying(true);
  };
  auto bottomResult = [&] { return run.track(NoteSide::Center)[0].result; };
  auto padResult = [&] { return run.track(NoteSide::Right)[0].result; };

  startOverlap(1.02f, 1, .99);
  press(10, overlapY, SDL_GetTicksNS());
  app.runFor(0);
  expect(!bottomResult() && padResult() == Judgment::Perfect,
         "the closer Pad wins in the overlap region");

  startOverlap(1, .98f, 1.01);
  press(10, overlapY, SDL_GetTicksNS());
  app.runFor(0);
  expect(bottomResult() == Judgment::Perfect && !padResult(),
         "a late press also only hits the closer chart time");

  startOverlap(1, 1, .99);
  inputChart.notesRight.push_back(
      {dnx::NoteId{12}, NoteType::Hold, 1, padPosition, .6f, dnx::NoteId{13}});
  inputChart.notesRight.push_back(
      {dnx::NoteId{13}, NoteType::Sub, 2, padPosition, .6f});
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(.99);
  state.session.setPlaying(true);
  press(10, overlapY, SDL_GetTicksNS());
  app.runFor(0);
  expect(bottomResult() == Judgment::Perfect &&
             padResult() == Judgment::Perfect &&
             run.track(NoteSide::Right)[1].result == Judgment::Perfect &&
             !run.track(NoteSide::Right)[2].result,
         "one press hits both lanes at the exact same time, including a "
         "stacked Tap and Hold head");

  startOverlap(1, 1.02f, .99);
  const auto chordTime = SDL_GetTicksNS();
  press(10, overlapY, chordTime);
  press(11, 960, chordTime);
  app.runFor(0);
  expect(bottomResult() == Judgment::Perfect &&
             padResult() == Judgment::Perfect,
         "two fingers with an identical input timestamp can hit both lanes "
         "at different chart times");

  auto pressBothInFrame = [&] {
    const auto now = SDL_GetTicksNS();
    press(11, 960, now - 12 * SDL_NS_PER_MS);
    press(10, overlapY, now - 4 * SDL_NS_PER_MS);
    app.runFor(0);
  };
  startOverlap(1, 1.015625f, .99);
  pressBothInFrame();
  expect(
      bottomResult() == Judgment::Perfect && padResult() == Judgment::Perfect,
      "distinct event timestamps keep both early hits in the overlap region");

  // Sakura Fubuki MEGA right-hand three-Hold pattern. The same positions
  // recur two sixteenth-note steps later, inside the Default Miss window.
  inputChart.leftRegion = inputChart.rightRegion = dnx::RegionType::None;
  inputChart.notesRight.clear();
  inputChart.barPerMin = 43.75;
  SessionTestAccess::prepared(state.session).windows =
      dnx::JudgeWindows::forLevel(dnx::LevelName::Hard)
          .scaledForTempo(inputChart.barPerMin);
  constexpr float nextChord = 1.125f;
  inputChart.notes = {
      {dnx::NoteId{20}, NoteType::Hold, 1, 2.4f, 1, dnx::NoteId{23}},
      {dnx::NoteId{21}, NoteType::Hold, 1, 3.3f, 1.2f, dnx::NoteId{24}},
      {dnx::NoteId{22}, NoteType::Hold, 1, 4.4f, 1, dnx::NoteId{25}},
      {dnx::NoteId{23}, NoteType::Sub, 1.0625f, 2.4f, 1},
      {dnx::NoteId{24}, NoteType::Sub, 1.0625f, 3.3f, 1.2f},
      {dnx::NoteId{25}, NoteType::Sub, 1.0625f, 4.4f, 1},
      {dnx::NoteId{26}, NoteType::Hold, nextChord, 4.4f, 1, dnx::NoteId{27}},
      {dnx::NoteId{27}, NoteType::Sub, 1.1875f, 4.4f, 1}};
  auto holdPress = [&](SDL_FingerID id, float position, Uint64 time) {
    const auto x = dnx::canvas::centerX +
                   (position / 5.f - .5f) * state.layout.pianoWidth();
    auto down = fingerEvent(SDL_EVENT_FINGER_DOWN, x / 1920, 940.f / 1080);
    down.tfinger.windowID = windowId(app);
    down.tfinger.fingerID = id;
    down.common.timestamp = time;
    auto up = down;
    up.type = SDL_EVENT_FINGER_UP;
    expect(SDL_PushEvent(&down) && SDL_PushEvent(&up), "queue a Hold press");
  };
  auto startHolds = [&] {
    app.setStage(dnx::Stage::Gameplay);
    app.seekBars(1);
    state.session.setPlaying(true);
  };
  for (bool splitFrames : {false, true}) {
    startHolds();
    const auto holdTime = SDL_GetTicksNS();
    holdPress(20, 2.9f, holdTime - 10 * SDL_NS_PER_MS);
    holdPress(21, 4.45f, holdTime - 8 * SDL_NS_PER_MS);
    if (splitFrames) {
      app.runFor(0);
    }
    holdPress(22, 4.9f,
              splitFrames ? SDL_GetTicksNS() : holdTime - 2 * SDL_NS_PER_MS);
    app.runFor(0);
    const auto holds = run.track(NoteSide::Center);
    expect(
        holds[0].result == Judgment::Perfect &&
            holds[1].result == Judgment::Perfect &&
            holds[2].result == Judgment::Perfect,
        "three fingers hit all heads, including the two covered by one finger");
    expect(!holds[6].result,
           "the redundant third press leaves the later Hold pending");

    SessionTestAccess::setBars(state.session, nextChord);
    holdPress(22, 4.9f, SDL_GetTicksNS());
    app.runFor(0);
    expect(holds[6].result == Judgment::Perfect,
           "a distinct on-time press can still hit the later Hold");
  }

  // Remove the nearer overlapping group to keep this press unambiguous.
  inputChart.notes.erase(inputChart.notes.begin(),
                         inputChart.notes.begin() + 6);
  startHolds();
  holdPress(22, 4.9f, SDL_GetTicksNS());
  app.runFor(0);
  expect(run.track(NoteSide::Center).front().result == Judgment::Miss,
         "an unambiguous press in the early Miss band still misses");

  // The narrow opening and ending streams repeat this exact pair.
  inputChart.notes = {
      {dnx::NoteId{30}, NoteType::Hold, 1, .85f, .5f, dnx::NoteId{32}},
      {dnx::NoteId{31}, NoteType::Hold, 1.0625f, .15f, .5f, dnx::NoteId{33}},
      {dnx::NoteId{32}, NoteType::Sub, 1.0625f, .85f, .5f},
      {dnx::NoteId{33}, NoteType::Sub, 1.125f, .15f, .5f}};
  constexpr double barsPerMillisecond = 43.75 / 60000;
  for (bool splitFrames : {false, true}) {
    startHolds();
    const auto now = SDL_GetTicksNS();
    SessionTestAccess::setBars(state.session,
                               1 + .0625 - 48 * barsPerMillisecond);
    holdPress(20, 1.1f, now - 38 * SDL_NS_PER_MS);
    if (splitFrames) {
      app.runFor(0);
    }
    holdPress(21, .61f, SDL_GetTicksNS());
    app.runFor(0);
    const auto narrow = run.track(NoteSide::Center);
    expect(narrow[0].result == Judgment::Perfect &&
               narrow[1].result == Judgment::Perfect,
           "a direct Hold press keeps its scope when it also grazes the "
           "preceding Hold");
  }

  manualTap.tfinger.x = .5f;
  manualTap.tfinger.y = 940.f / 1080;
  manualRelease = manualTap;
  manualRelease.type = SDL_EVENT_FINGER_UP;
  // A tap to hit an isolated Chain must stay in the Chain's group.
  const float afterChain =
      1 + (state.session.windows().good + state.session.windows().miss) / 2;
  inputChart.notes = {{dnx::NoteId{40}, NoteType::Chain, 1, 2, 1},
                      {dnx::NoteId{41}, NoteType::Tap, afterChain, 2, 1}};
  for (bool slide : {false, true}) {
    app.setStage(dnx::Stage::Gameplay);
    app.seekBars(.995);
    state.session.setPlaying(true);
    auto event =
        fingerEvent(SDL_EVENT_FINGER_DOWN, slide ? .2f : .5f, 940.f / 1080);
    event.tfinger.windowID = windowId(app);
    event.tfinger.fingerID = 30;
    event.common.timestamp = SDL_GetTicksNS();
    expect(SDL_PushEvent(&event), "queue Chain press");
    if (slide) {
      event.type = SDL_EVENT_FINGER_MOTION;
      event.tfinger.x = .5f;
      expect(SDL_PushEvent(&event), "queue Chain slide");
    }
    event.type = SDL_EVENT_FINGER_UP;
    expect(SDL_PushEvent(&event), "release Chain finger");
    app.runFor(0);
    const auto chain = run.track(NoteSide::Center);
    expect(chain[0].result == Judgment::Perfect && !chain[1].result,
           "hitting a Chain does not prematurely Miss a later Tap");
    tapAt(afterChain);
    expect(chain[1].result == Judgment::Perfect,
           "the following Tap still hits when pressed on time");
  }

  auto overlappingChainAndTap = [&](float chainTime, float tapTime,
                                    double pressTime, float tapPosition,
                                    bool tapWins) {
    const dnx::Note chain{dnx::NoteId{45}, NoteType::Chain, chainTime, 2, 1};
    const dnx::Note tap{dnx::NoteId{46}, NoteType::Tap, tapTime, tapPosition,
                        .5f};
    const bool chainFirst = chainTime < tapTime;
    inputChart.notes =
        chainFirst ? std::vector{chain, tap} : std::vector{tap, chain};
    app.setStage(dnx::Stage::Gameplay);
    app.seekBars(.99);
    state.session.setPlaying(true);
    tapAt(pressTime);
    const auto results = run.track(NoteSide::Center);
    const auto &chainResult = results[chainFirst ? 0 : 1].result;
    const auto &tapResult = results[chainFirst ? 1 : 0].result;
    expect(tapWins ? tapResult == Judgment::Perfect && !chainResult
                   : chainResult == Judgment::Perfect && !tapResult,
           "only a direct Perfect Tap takes priority over the closer Chain");
  };
  const float closeTime = 1 + 20 * barsPerMillisecond;
  overlappingChainAndTap(1, closeTime, 1 + 5 * barsPerMillisecond, 2.25f, true);
  overlappingChainAndTap(closeTime, 1, 1 + 13 * barsPerMillisecond, 2.25f,
                         true);
  overlappingChainAndTap(1, closeTime, 1 + 5 * barsPerMillisecond, 2.7f, false);
  const float goodOnly =
      1 + (state.session.windows().perfect + state.session.windows().good) / 2;
  overlappingChainAndTap(1, goodOnly, 1, 2.25f, false);

  inputChart.notes = {
      {dnx::NoteId{40}, NoteType::Chain, 1, 2, 1},
      {dnx::NoteId{41}, NoteType::Tap, 1, 2, 1},
      {dnx::NoteId{42}, NoteType::Hold, 1, 2, 1, dnx::NoteId{43}},
      {dnx::NoteId{43}, NoteType::Sub, 1.25f, 2, 1},
      {dnx::NoteId{44}, NoteType::Tap, afterChain, 2, 1}};
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(.995);
  state.session.setPlaying(true);
  tapAt(.995);
  const auto stackedHeads = run.track(NoteSide::Center);
  expect(stackedHeads[0].result == Judgment::Perfect &&
             stackedHeads[1].result == Judgment::Perfect &&
             stackedHeads[2].result == Judgment::Perfect &&
             !stackedHeads[4].result,
         "one press hits a same-time Chain, Tap and Hold head only");

  app.shutdown();
  std::println("pointer input conversion and touch deduplication passed");
  return 0;
}
