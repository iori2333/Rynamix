#include <utility>

#include <dnx/game/session.h>
#include <dnx/tests/test.h>

namespace {
using namespace dnx;
using namespace dnx::game;

PreparedChart holdChart() {
  Chart chart;
  chart.barPerMin = 60;
  chart.notes = {{NoteId{0}, NoteType::Hold, 1, 2, 1, NoteId{1}},
                 {NoteId{1}, NoteType::Sub, 1.5f, 2, 1}};
  return {std::move(chart), {.04f, .1f, .16f}};
}

void recordAndReplay() {
  Session live(holdChart());
  StartInfo options{};
  options.bleed = true;
  options.initialHealth = 1000;
  options.record = true;
  options.durations.allPerfect = .5;
  live.start(options);
  live.beginLeadIn();
  near(live.backgroundTime().value(), 0, 1e-6,
       "lead-in does not rewind the BGA");
  near(live.visualBars({.5f}), -2., 1e-6,
       "lead-in reveals the whole travel path");
  expect(!live.advanceLeadIn(.9) && !live.playing() && live.advanceLeadIn(.1) &&
             live.playing(),
         "the lead-in starts playback exactly once");
  PointerFrame touches;
  touches.push({{}, PointerFrame::Phase::Down, 960, 940, 900'000'000});
  const auto head = live.step(
      {touches, .01, 1'000'000'000, true, AudioSnapshot{1.1, 4, true}, {}});
  expect(head.hits ==
                 std::vector<HitEvent>{{NoteType::Hold, Judgment::Perfect}} &&
             live.judgments().score().perfect == 1,
         "an event delivered 100 ms late uses its original time");
  touches.beginFrame();
  live.setPlaying(false);
  live.step({touches, 2, 2'000'000'000, true, {}, {}});
  near(live.backgroundTime().value(), 1.1, 1e-6, "BGA uses paused song time");
  near(live.nowBars(), 1.1, 1e-6, "pausing freezes a held note");
  live.setPlaying(true);
  const auto tail = live.step(
      {touches, .01, 3'000'000'000, true, AudioSnapshot{1.5, 4, true}, {}});
  expect(tail.hits ==
                 std::vector<HitEvent>{{NoteType::Sub, Judgment::Perfect}} &&
             live.ending().kind == EndingKind::AllPerfect,
         "manual tail emits a hit");
  expect(!live.backgroundTime(), "ending freezes the BGA");
  expect(!live.step({touches, .5, 0, false, AudioSnapshot{2, 4, true}, {}})
                 .finished &&
             live.step({touches, .1, 0, false, AudioSnapshot{4, 4, false}, {}})
                 .finished,
         "success waits for both the clip and music");
  const auto result = live.takeResult();
  expect(result && result->health == 1040 && result->recording.size() == 2 &&
             result->recording.front().events.front().timestamp ==
                 100'000'000 &&
             !live.takeResult(),
         "only active frames are recorded and delivered once");

  Session replay(holdChart());
  options.record = false;
  replay.start(options);
  replay.setPlaying(true);
  const PointerFrame empty;
  const auto caughtUp =
      replay.step({empty, 1.6, 1, false, {}, result->recording});
  expect(caughtUp.hits ==
                 std::vector<HitEvent>{{NoteType::Hold, Judgment::Perfect},
                                       {NoteType::Sub, Judgment::Perfect}} &&
             replay.judgments().health().current == result->health &&
             replay.judgments().score().perfect == 2,
         "one update replays both frames in order, independent of the local "
         "clock");
  const auto track = replay.judgments().track(NoteSide::Center);
  near(track[0].time, 1, 1e-6, "recorded head time");
  near(track[1].time, 1.5, 1e-6, "recorded release time");
}

void failureAndMixer() {
  auto prepared = holdChart();
  prepared.chart.leftRegion = RegionType::Mixer;
  Session play(std::move(prepared));
  StartInfo options{};
  options.bleed = true;
  options.initialHealth = 500;
  options.record = true;
  options.durations.failed = 2;
  play.start(options);
  play.setPlaying(true);
  PointerFrame pointers;
  pointers.push({{}, PointerFrame::Phase::Down, 60, 400, 0});
  play.step({pointers, .1, 0, true, {}, {}});
  expect(play.mixer().captured[0] && play.mixer().positions[0] == 400,
         "a pointer owns the mixer without a field renderer");
  pointers.reset();
  auto miss =
      play.step({pointers, .01, 0, true, AudioSnapshot{1.2, 5, true}, {}});
  expect(miss.hits.empty() && miss.playFailure && miss.fadeOut == 2 &&
             play.ending().failed(),
         "failure requests one fade and no hit sound");
  auto ending =
      play.step({pointers, .5, 0, false, AudioSnapshot{5, 5, false}, {}});
  expect(!ending.finished && !ending.playFailure && !ending.fadeOut &&
             play.step({pointers, 1.5, 0, false, {}, {}}).finished,
         "early music completion does not cut the failure clip short");
  auto result = play.takeResult();
  expect(result && result->failed && result->recording.empty(),
         "no replay for failed play");
  play.restart();
  expect(!play.ending().active() && !play.mixer().captured[0] &&
             play.mixer().positions[0] == canvas::centerY &&
             play.judgments().score().miss == 0 &&
             play.judgments().health().current == 500 && play.recording(),
         "restart resets judgment, mixer and presentation clocks");
  play.seek(.25);
  expect(!play.recording() && play.nowBars() == .25,
         "seeking discards the recording");
  expect(!EndingState{EndingKind::Cleared}.advance(0, false, {}) &&
             EndingState{EndingKind::Cleared}.advance(0, true, {}),
         "ordinary clear waits for music");

  // Good hits report Judgment::Good in StepOutput::hits.
  Chart goodChart;
  goodChart.barPerMin = 60;
  goodChart.notes = {{NoteId{0}, NoteType::Tap, 1, 2, 1}};
  Session goodSession({std::move(goodChart), {.04f, .1f, .16f}});
  goodSession.start(options);
  goodSession.setPlaying(true);
  PointerFrame lateTap;
  lateTap.push({{}, PointerFrame::Phase::Down, 960, 940, 0});
  const auto goodHit = goodSession.step(
      {lateTap, .01, 0, true, AudioSnapshot{1.07, 4, true}, {}});
  expect(goodHit.hits == std::vector<HitEvent>{{NoteType::Tap, Judgment::Good}},
         "Good hit carries Judgment::Good for hit sound selection");

  // Positive audioOffsetSeconds delays chart/judgment time relative to audio.
  Chart offsetChart;
  offsetChart.barPerMin = 60;
  offsetChart.notes = {{NoteId{0}, NoteType::Tap, 1, 2, 1}};
  Session offsetSession({std::move(offsetChart), {.04f, .1f, .16f}});
  StartInfo offsetOpts{};
  offsetOpts.audioOffsetSeconds = 0.08;
  offsetSession.start(offsetOpts);
  offsetSession.setPlaying(true);
  PointerFrame empty;
  offsetSession.step({empty, .01, 0, true, AudioSnapshot{0.02, 4, true}, {}});
  near(offsetSession.backgroundTime().value(), 0, 1e-6,
       "BGA time clamps to zero when offset shifts before song start");
  PointerFrame delayedTap;
  delayedTap.push({{}, PointerFrame::Phase::Down, 960, 940, 0});
  const auto offsetHit = offsetSession.step(
      {delayedTap, .01, 0, true, AudioSnapshot{1.08, 4, true}, {}});
  expect(offsetHit.hits ==
             std::vector<HitEvent>{{NoteType::Tap, Judgment::Perfect}},
         "audio offset shifts judgment clock so delayed audio hits Perfect");
}
} // namespace

int testMain() {
  recordAndReplay();
  failureAndMixer();
  return 0;
}
