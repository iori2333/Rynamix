#include <algorithm>

#include <dnx/game/geometry.h>
#include <dnx/game/session.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  using Phase = PointerFrame::Phase;
  Chart chart;
  auto windows = JudgeWindows::forLevel(LevelName::Normal).scaledForTempo(60);
  auto mode = AutoMode::LeftRightAuto;
  game::Session session;
  const auto &run = session.judgments();
  PointerFrame frame;
  double bars = 0;
  std::uint64_t now = 1'000'000'000;
  auto start = [&](double position) {
    frame.reset();
    session = game::Session({chart, windows});
    game::StartInfo info{};
    info.autoplay.mode = mode;
    session.start(info);
    session.seek(position);
    session.setPlaying(true);
    bars = position;
  };
  auto pointer = [&](int id, Phase phase, float x, float y,
                     std::uint64_t time) {
    expect(frame.push({{PointerFrame::Source::Touch, PointerFrame::DeviceId{1},
                        static_cast<PointerFrame::FingerId>(id)},
                       phase,
                       x,
                       y,
                       time}),
           "accept pointer sample");
  };
  auto pressAt = [&](int id, float x, float y, std::uint64_t down,
                     std::uint64_t up = 0) {
    pointer(id, Phase::Down, x, y, down);
    pointer(id, Phase::Up, x, y, up ? up : down);
  };
  // Audio anchors the chart position. Event ages remain independent of the host
  // clock.
  auto step = [&](double position) {
    const auto seconds = audioSeconds(position, chart);
    session.step({frame,
                  seconds - audioSeconds(bars, chart),
                  now,
                  true,
                  game::AudioSnapshot{seconds, 10, true},
                  {}});
    bars = position;
    now += 16'000'000;
    frame.beginFrame();
  };
  chart.timeOffset = 0;
  chart.barPerMin = 60;
  chart.leftRegion = RegionType::Mixer;
  chart.rightRegion = RegionType::Pad;
  chart.notes = {{NoteId{1}, NoteType::Tap, .75f, 2, 1},
                 {NoteId{2}, NoteType::Tap, .8f, 2, 1},
                 {NoteId{3}, NoteType::Tap, .925f, 2, 1}};
  chart.notesLeft = {{NoteId{4}, NoteType::Chain, .79f, 2, 1}};
  chart.notesRight = {{NoteId{5}, NoteType::Tap, .8f, 2, 1}};
  start(.74);
  pressAt(1, 960, 940, now - 50'000'000, now - 40'000'000);
  pressAt(1, 960, 940, now);
  step(.8f);
  expect(run.track(NoteSide::Center)[0].result == Judgment::Perfect &&
             run.track(NoteSide::Center)[1].result == Judgment::Perfect &&
             !run.track(NoteSide::Center)[2].result,
         "distinct touch samples in one render frame hit distinct notes "
         "without consuming a later overlapping note");
  expect(run.track(NoteSide::Left)[0].result == Judgment::Perfect &&
             run.track(NoteSide::Right)[0].result == Judgment::Perfect,
         "manual input preserves both pending side Auto judgments");

  auto tapAt = [&](double bars) {
    pressAt(1, 960, 940, now);
    step(bars);
  };
  const float tapInterval = (windows.perfect + windows.good) / 2;
  chart.notes = {{NoteId{1}, NoteType::Tap, 1, 2, 1},
                 {NoteId{2}, NoteType::Tap, 1 + tapInterval, 2, 1}};
  start(1);
  tapAt(1 + (windows.perfect + tapInterval) / 2);
  const auto orderedTaps = run.track(NoteSide::Center);
  expect(orderedTaps[0].result == Judgment::Good && !orderedTaps[1].result,
         "an older playable Tap takes priority over a closer Tap");
  tapAt(1 + tapInterval);
  expect(orderedTaps[1].result == Judgment::Perfect,
         "a second press hits the next Tap after recovering the older one");

  const float earlyMiss = (windows.good + windows.miss) / 2;
  chart.notes = {{NoteId{1}, NoteType::Tap, 1, 2, 1},
                 {NoteId{2}, NoteType::Tap, 1 + earlyMiss, 2, 1},
                 {NoteId{3}, NoteType::Tap, 1 + earlyMiss, 2.1f, 1},
                 {NoteId{4}, NoteType::Tap, 1 + 2 * earlyMiss, 2, 1}};
  start(1 - earlyMiss);
  tapAt(1 - earlyMiss);
  const auto drift = run.track(NoteSide::Center);
  expect(drift[0].result == Judgment::Miss && drift[0].time < 1,
         "an unambiguous early Tap still records a Miss immediately");
  tapAt(1);
  expect(!drift[1].result && !drift[2].result,
         "an on-time press at the missed Tap cannot consume the next group");
  tapAt(1 + earlyMiss);
  expect(drift[1].result == Judgment::Perfect &&
             drift[2].result == Judgment::Perfect && !drift[3].result,
         "the next press still hits both same-time Taps without drifting");
  tapAt(1 + 2 * earlyMiss);
  expect(drift[3].result == Judgment::Perfect,
         "the following group is still playable");

  mode = AutoMode::Off;
  chart.notes.clear();
  chart.leftRegion = RegionType::None;
  chart.notesLeft.clear();
  chart.notesRight = {{NoteId{8}, NoteType::Hold, 1, .5f, 4, NoteId{9}},
                      {NoteId{9}, NoteType::Sub, 1, .5f, 4},
                      {NoteId{6}, NoteType::Tap, 1, .5f, 4},
                      {NoteId{7}, NoteType::Tap, 1, .5f, 4}};
  start(.99);
  pressAt(1, 1728, 540, now);
  step(.99);
  expect(run.score().perfect == 4 && run.score().miss == 0,
         "a side Pad press can hit a Hold and two Taps with the same timing "
         "and hit area, including a zero-length Hold tail");

  chart.notesRight[1].time = 2;
  std::ranges::stable_sort(chart.notesRight, {}, &Note::time);
  start(.99);
  pressAt(1, 1728, 540, now);
  step(.99);
  const auto pad = run.track(NoteSide::Right);
  expect(pad[0].result == Judgment::Perfect &&
             pad[1].result == Judgment::Perfect &&
             pad[2].result == Judgment::Perfect && !pad[3].result,
         "a simultaneous Tap and Hold head can hit while the later Hold "
         "tail is still pending after the finger lifts");

  constexpr float overlapX = 1610;
  constexpr float overlapY = 840;
  const float bottomPosition = pianoTouchRectX(overlapX);
  const float padPosition = sideTouchRectX(overlapY);
  auto press = [&](int id, float y, std::uint64_t time) {
    pressAt(id, overlapX, y, time);
  };
  auto startOverlap = [&](float bottomTime, float padTime, double startBars) {
    chart.notes = {
        {NoteId{10}, NoteType::Tap, bottomTime, bottomPosition, .6f}};
    chart.notesRight = {{NoteId{11}, NoteType::Tap, padTime, padPosition, .6f}};
    start(startBars);
  };
  auto bottomResult = [&] { return run.track(NoteSide::Center)[0].result; };
  auto padResult = [&] { return run.track(NoteSide::Right)[0].result; };

  startOverlap(1.02f, 1, .99);
  press(10, overlapY, now);
  step(bars);
  expect(!bottomResult() && padResult() == Judgment::Perfect,
         "the closer Pad wins in the overlap region");

  startOverlap(1, .98f, 1.01);
  press(10, overlapY, now);
  step(bars);
  expect(bottomResult() == Judgment::Perfect && !padResult(),
         "a late press also only hits the closer chart time");

  startOverlap(1, 1, .99);
  chart.notesRight.push_back(
      {NoteId{12}, NoteType::Hold, 1, padPosition, .6f, NoteId{13}});
  chart.notesRight.push_back({NoteId{13}, NoteType::Sub, 2, padPosition, .6f});
  start(.99);
  press(10, overlapY, now);
  step(bars);
  expect(bottomResult() == Judgment::Perfect &&
             padResult() == Judgment::Perfect &&
             run.track(NoteSide::Right)[1].result == Judgment::Perfect &&
             !run.track(NoteSide::Right)[2].result,
         "one press hits both lanes at the exact same time, including a "
         "stacked Tap and Hold head");

  startOverlap(1, 1.02f, .99);
  const auto chordTime = now;
  press(10, overlapY, chordTime);
  press(11, 960, chordTime);
  step(bars);
  expect(bottomResult() == Judgment::Perfect &&
             padResult() == Judgment::Perfect,
         "two fingers with an identical input timestamp can hit both lanes "
         "at different chart times");

  auto pressBothInFrame = [&] {
    press(11, 960, now - 12 * 1'000'000);
    press(10, overlapY, now - 4 * 1'000'000);
    step(bars);
  };
  startOverlap(1, 1.015625f, .99);
  pressBothInFrame();
  expect(
      bottomResult() == Judgment::Perfect && padResult() == Judgment::Perfect,
      "distinct event timestamps keep both early hits in the overlap region");

  // Sakura Fubuki MEGA right-hand three-Hold pattern. The same positions
  // recur two sixteenth-note steps later, inside the Default Miss window.
  chart.leftRegion = chart.rightRegion = RegionType::None;
  chart.notesRight.clear();
  chart.barPerMin = 43.75;
  windows =
      JudgeWindows::forLevel(LevelName::Hard).scaledForTempo(chart.barPerMin);
  constexpr float nextChord = 1.125f;
  chart.notes = {{NoteId{20}, NoteType::Hold, 1, 2.4f, 1, NoteId{23}},
                 {NoteId{21}, NoteType::Hold, 1, 3.3f, 1.2f, NoteId{24}},
                 {NoteId{22}, NoteType::Hold, 1, 4.4f, 1, NoteId{25}},
                 {NoteId{23}, NoteType::Sub, 1.0625f, 2.4f, 1},
                 {NoteId{24}, NoteType::Sub, 1.0625f, 3.3f, 1.2f},
                 {NoteId{25}, NoteType::Sub, 1.0625f, 4.4f, 1},
                 {NoteId{26}, NoteType::Hold, nextChord, 4.4f, 1, NoteId{27}},
                 {NoteId{27}, NoteType::Sub, 1.1875f, 4.4f, 1}};
  auto holdPress = [&](int id, float position, std::uint64_t time) {
    const auto x =
        canvas::centerX + (position / 5.f - .5f) * game::field::pianoWidth;
    pressAt(id, x, 940, time);
  };
  auto startHolds = [&] { start(1); };
  for (bool splitFrames : {false, true}) {
    startHolds();
    const auto holdTime = now;
    holdPress(20, 2.9f, holdTime - 10 * 1'000'000);
    holdPress(21, 4.45f, holdTime - 8 * 1'000'000);
    if (splitFrames) {
      step(bars);
    }
    holdPress(22, 4.9f, splitFrames ? now : holdTime - 2 * 1'000'000);
    step(bars);
    const auto holds = run.track(NoteSide::Center);
    expect(
        holds[0].result == Judgment::Perfect &&
            holds[1].result == Judgment::Perfect &&
            holds[2].result == Judgment::Perfect,
        "three fingers hit all heads, including the two covered by one finger");
    expect(!holds[6].result,
           "the redundant third press leaves the later Hold pending");

    bars = nextChord;
    holdPress(22, 4.9f, now);
    step(bars);
    expect(holds[6].result == Judgment::Perfect,
           "a distinct on-time press can still hit the later Hold");
  }

  // Remove the nearer overlapping group to keep this press unambiguous.
  chart.notes.erase(chart.notes.begin(), chart.notes.begin() + 6);
  startHolds();
  holdPress(22, 4.9f, now);
  step(bars);
  expect(run.track(NoteSide::Center).front().result == Judgment::Miss,
         "an unambiguous press in the early Miss band still misses");

  // The narrow opening and ending streams repeat this exact pair.
  chart.notes = {{NoteId{30}, NoteType::Hold, 1, .85f, .5f, NoteId{32}},
                 {NoteId{31}, NoteType::Hold, 1.0625f, .15f, .5f, NoteId{33}},
                 {NoteId{32}, NoteType::Sub, 1.0625f, .85f, .5f},
                 {NoteId{33}, NoteType::Sub, 1.125f, .15f, .5f}};
  constexpr double barsPerMillisecond = 43.75 / 60000;
  for (bool splitFrames : {false, true}) {
    startHolds();
    bars = 1 + .0625 - 48 * barsPerMillisecond;
    holdPress(20, 1.1f, now - 38 * 1'000'000);
    if (splitFrames) {
      step(bars);
    }
    holdPress(21, .61f, now);
    step(bars);
    const auto narrow = run.track(NoteSide::Center);
    expect(narrow[0].result == Judgment::Perfect &&
               narrow[1].result == Judgment::Perfect,
           "a direct Hold press keeps its scope when it also grazes the "
           "preceding Hold");
  }

  // A tap to hit an isolated Chain must stay in the Chain's group.
  const float afterChain = 1 + (windows.good + windows.miss) / 2;
  chart.notes = {{NoteId{40}, NoteType::Chain, 1, 2, 1},
                 {NoteId{41}, NoteType::Tap, afterChain, 2, 1}};

  for (bool slide : {false, true}) {
    start(.995);
    pointer(30, Phase::Down, slide ? 384 : 960, 940, now);
    if (slide) {
      pointer(30, Phase::Move, 960, 940, now);
    }
    pointer(30, Phase::Up, 960, 940, now);
    step(.995);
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
    const Note chain{NoteId{45}, NoteType::Chain, chainTime, 2, 1};
    const Note tap{NoteId{46}, NoteType::Tap, tapTime, tapPosition, .5f};
    const bool chainFirst = chainTime < tapTime;
    chart.notes =
        chainFirst ? std::vector{chain, tap} : std::vector{tap, chain};
    start(.99);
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
  const float goodOnly = 1 + (windows.perfect + windows.good) / 2;
  overlappingChainAndTap(1, goodOnly, 1, 2.25f, false);

  chart.notes = {{NoteId{40}, NoteType::Chain, 1, 2, 1},
                 {NoteId{41}, NoteType::Tap, 1, 2, 1},
                 {NoteId{42}, NoteType::Hold, 1, 2, 1, NoteId{43}},
                 {NoteId{43}, NoteType::Sub, 1.25f, 2, 1},
                 {NoteId{44}, NoteType::Tap, afterChain, 2, 1}};
  start(.995);
  tapAt(.995);
  const auto stackedHeads = run.track(NoteSide::Center);
  expect(stackedHeads[0].result == Judgment::Perfect &&
             stackedHeads[1].result == Judgment::Perfect &&
             stackedHeads[2].result == Judgment::Perfect &&
             !stackedHeads[4].result,
         "one press hits a same-time Chain, Tap and Hold head only");

  // 1) Explicit Pad lane allows Chain notes judged with Piano-style press &
  // slide rules (no Mixer slider).
  Chart padChain;
  padChain.barPerMin = 30.f;
  padChain.leftRegion = RegionType::Pad;
  padChain.rightRegion = RegionType::None;
  padChain.notesLeft = {
      {NoteId{0}, NoteType::Chain, 1.0f, 2.0f, 1.0f}, // hit by fresh press
      {NoteId{1}, NoteType::Chain, 1.25f, 3.0f,
       1.0f}, // hit by continuous slide
  };
  chart = padChain;
  mode = AutoMode::Off;
  windows = JudgeWindows{};
  start(1.0);
  const float padChainY0 = mixerNoteCenter(chart.notesLeft[0]);
  const float padChainY1 = mixerNoteCenter(chart.notesLeft[1]);
  pointer(58, Phase::Down, 110, padChainY0, now);
  step(1.0);
  expect(run.track(NoteSide::Left)[0].result == Judgment::Perfect &&
             !session.mixer().captured[0].has_value(),
         "explicit Pad lane scores Chain on fresh press without Mixer slider");
  pointer(58, Phase::Move, 110, padChainY1, now);
  step(1.25);
  expect(run.track(NoteSide::Left)[1].result == Judgment::Perfect &&
             !session.mixer().captured[0].has_value(),
         "explicit Pad lane scores Chain on continuous slide like Piano");
  pointer(58, Phase::Up, 110, padChainY1, now);

  // 2) Auto mode infers initial region from first note (empty -> None) and
  // dynamically switches Pad <-> Mixer mid-chart.
  Chart dyn;
  dyn.barPerMin = 30.f; // 2.0s per bar
  dyn.leftRegion = RegionType::Auto;
  dyn.rightRegion = RegionType::Auto;
  dyn.notesLeft = {
      {NoteId{0}, NoteType::Tap, 1.0f, 2.0f, 1.0f},   // Pad (inferred)
      {NoteId{1}, NoteType::Chain, 2.0f, 2.0f, 1.0f}, // Mixer (auto-switched)
      {NoteId{2}, NoteType::Tap, 3.0f, 2.0f, 1.0f},   // Pad (auto-switched)
  };
  expect(
      dyn.initialRegion(NoteSide::Left) == RegionType::Pad &&
          dyn.initialRegion(NoteSide::Right) == RegionType::None,
      "side initial region is inferred from the first note or None if empty");
  // Verify Mirror automatically mirrors derived side switches.
  const auto mirroredDyn = prepareChart(dyn, {.mirror = true});
  expect(
      mirroredDyn.chart.initialRegion(NoteSide::Right) == RegionType::Pad &&
          mirroredDyn.chart.initialRegion(NoteSide::Left) == RegionType::None &&
          mirroredDyn.chart.regionAt(NoteSide::Right, 1.0) == RegionType::Pad &&
          mirroredDyn.chart.regionAt(NoteSide::Right, 2.0) ==
              RegionType::Mixer &&
          mirroredDyn.chart.regionAt(NoteSide::Right, 3.0) == RegionType::Pad,
      "Mirror swaps note-driven side mode transitions cleanly");

  chart = dyn;
  mode = AutoMode::Off;
  windows = JudgeWindows{};
  start(1.0);
  expect(run.score().total == 3,
         "all mixed Pad/Mixer notes on enabled side lane count toward total");

  // 1) Bar 1.0 (Pad): tap on Left Pad hits note 0.
  const float leftY = mixerNoteCenter(chart.notesLeft[0]);
  pointer(60, Phase::Down, 110, leftY, now);
  pointer(60, Phase::Up, 110, leftY, now);
  step(1.0);
  expect(run.track(NoteSide::Left)[0].result == Judgment::Perfect,
         "Left Pad tap scores before Pad->Mixer switch");

  // 2) Bar 2.0 (Mixer): holding finger in Left Mixer region captures slider and
  // scores note 1, preserving slider position across segments.
  const float highY = 300.f;
  pointer(61, Phase::Down, 110, leftY, now);
  step(2.0);
  expect(session.mixer().captured[0].has_value() &&
             run.track(NoteSide::Left)[1].result == Judgment::Perfect,
         "Left Mixer slider captures and scores Chain after Pad->Mixer switch");
  pointer(61, Phase::Move, 110, highY, now);
  step(2.1);
  const float savedSliderY = session.mixer().positions[0];

  // 3) Bar 3.0 (Pad again): Mixer capture is released, slider position is
  // preserved, and fresh Pad press hits note 2.
  pointer(61, Phase::Up, 110, highY, now);
  pointer(62, Phase::Down, 110, leftY, now);
  pointer(62, Phase::Up, 110, leftY, now);
  step(3.0);
  expect(!session.mixer().captured[0].has_value() &&
             session.mixer().positions[0] == savedSliderY &&
             run.track(NoteSide::Left)[2].result == Judgment::Perfect,
         "Mixer->Pad switch releases capture, preserves slider Y, and restores "
         "Pad taps");

  // 4) AutoPlay Mixer pre-positions ahead of an upcoming Pad->Mixer switch.
  game::MixerState autoMixer;
  Chart autoSwitch = dyn;
  autoSwitch.notesLeft[1].position = 4.0f; // near top of left rail
  const float targetY = mixerNoteCenter(autoSwitch.notesLeft[1]);
  autoMixer.advance(autoSwitch, 1.85, 0.1, {.mode = AutoMode::FullAuto});
  expect(std::abs(autoMixer.positions[0] - targetY) <
             std::abs(canvas::centerY - targetY),
         "AutoPlay pre-positions Mixer slider before Pad->Mixer transition");

  return 0;
}
