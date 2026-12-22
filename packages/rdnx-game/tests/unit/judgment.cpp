#include <cmath>
#include <print>
#include <stdexcept>
#include <tuple>

#include <dnx/game/geometry.h>
#include <dnx/game/judgment.h>
#include <dnx/tests/test.h>

void sameRun(const dnx::JudgmentRun &a, const dnx::JudgmentRun &b) {
  const auto &x = a.score();
  const auto &y = b.score();
  expect(x.perfect == y.perfect && x.good == y.good && x.miss == y.miss &&
             x.comboPeak == y.comboPeak,
         "judgment counts must not depend on frame pacing");
  expect(a.combo() == b.combo() && a.health().current == b.health().current,
         "combo and health must not depend on frame pacing");
  for (auto side :
       {dnx::NoteSide::Center, dnx::NoteSide::Left, dnx::NoteSide::Right}) {
    const auto first = a.track(side), second = b.track(side);
    for (std::size_t i = 0; i < first.size(); ++i) {
      expect(first[i].result == second[i].result &&
                 first[i].time == second[i].time,
             "seeded note results must remain stable");
    }
  }
}

int testMain() {
  const dnx::Score denseScore{5000, 0, 0, 5000, 5000};
  check(denseScore.value() == 1000000,
        "Dense charts must not overflow score arithmetic");

  using namespace dnx;
  const std::array indexed{Note{NoteId{0}}, Note{NoteId{1}}, Note{NoteId{2}}};
  const std::span<const Note> indexedSpan(indexed);
  expect(findNoteById(indexedSpan, NoteId{2}) == indexedSpan.begin() + 2,
         "native note IDs resolve directly to their indices");
  const std::array reordered{Note{NoteId{20}}, Note{NoteId{2}},
                             Note{NoteId{7}}};
  const std::span<const Note> reorderedSpan(reordered);
  expect(findNoteById(reorderedSpan, NoteId{2}) == reorderedSpan.begin() + 1 &&
             findNoteById(reorderedSpan, NoteId{20}) == reorderedSpan.begin() &&
             findNoteById(reorderedSpan, noNote) == reorderedSpan.end() &&
             findNoteById(reorderedSpan, NoteId{99}) == reorderedSpan.end(),
         "imported and reordered IDs retain lookup and missing-ID behavior");
  auto near = [](float value, float expected) {
    return std::abs(value - expected) < 1e-5f;
  };
  const Note overlapNote{dnx::NoteId{0}, NoteType::Tap, 1, 2, 1};
  expect(touchRectOverlapsNote(overlapNote, 1.9f, .6f) &&
             touchRectOverlapsNote(overlapNote, 2.5f, .6f) &&
             !touchRectOverlapsNote(overlapNote, 3.1f, .6f),
         "note matching uses strict touch-rectangle overlap");
  {
    const auto base = JudgeWindows::forLevel(LevelName::Hard);

    for (const auto &[barPerMin, bounded] :
         std::array{std::pair{24.f, 30.f}, std::pair{38.75f, 38.75f},
                    std::pair{75.f, 40.f}}) {
      const auto windows = base.scaledForTempo(barPerMin);
      expect(near(windows.perfectSec(barPerMin), base.perfectSec(bounded)) &&
                 near(windows.goodSec(barPerMin), base.goodSec(bounded)) &&
                 near(windows.missSec(barPerMin), base.missSec(bounded)),
             "real-time judgment windows are bounded at 120 and 160 BPM");
      const auto fixed = base.scaledForTempo(barPerMin, JudgeMode::Fixed);
      expect(near(fixed.perfectSec(barPerMin), base.perfectSec(40)) &&
                 near(fixed.goodSec(barPerMin), base.goodSec(40)) &&
                 near(fixed.missSec(barPerMin), base.missSec(40)),
             "Fixed always uses the difficulty's 160 BPM windows");
      const auto strict = base.scaledForTempo(barPerMin, JudgeMode::Strict);
      expect(near(strict.perfectSec(barPerMin), .040f) &&
                 near(strict.goodSec(barPerMin), .110f) &&
                 near(strict.missSec(barPerMin), .160f),
             "Strict uses 40, 110 and 160 millisecond windows at every tempo");
    }
  }
  Score rounded;
  rounded.total = 7;
  rounded.good = 3;
  rounded.comboPeak = 1;
  expect(rounded.value() == 247999,
         "score truncates base and Good contributions separately, matching "
         "set_m_score");

  for (const auto &[threshold, lower, upper] :
       std::array{std::tuple{400000, Grade::F, Grade::E},
                  std::tuple{500000, Grade::E, Grade::D},
                  std::tuple{600000, Grade::D, Grade::C},
                  std::tuple{700000, Grade::C, Grade::B},
                  std::tuple{800000, Grade::B, Grade::A},
                  std::tuple{900000, Grade::A, Grade::S},
                  std::tuple{950000, Grade::S, Grade::X},
                  std::tuple{980000, Grade::X, Grade::Y},
                  std::tuple{999999, Grade::Y, Grade::O}}) {
    Score boundary;
    boundary.total = 920000;
    boundary.perfect = threshold;
    expect(boundary.grade() == lower,
           "grade threshold uses strict greater-than");
    ++boundary.perfect;
    expect(boundary.grade() == upper,
           "grade advances immediately above threshold");
  }

  Chart chart;
  chart.barPerMin = 45;
  chart.leftRegion = RegionType::Mixer;
  chart.rightRegion = RegionType::Pad;
  chart.notes = {{dnx::NoteId{0}, NoteType::Tap, 1, 2, 1},
                 {dnx::NoteId{1}, NoteType::Hold, 2, 1, 1, dnx::NoteId{2}},
                 {dnx::NoteId{2}, NoteType::Sub, 3, 1, 1},
                 {dnx::NoteId{3}, NoteType::Bar, 4, 0, 0}};
  chart.notesLeft = {{dnx::NoteId{10}, NoteType::Chain, 1.05f, 2, 1},
                     {dnx::NoteId{11}, NoteType::Tap, 2.05f, 2, 1}};
  chart.notesRight = {{dnx::NoteId{20}, NoteType::Tap, 1.1f, 2, 1}};
  const auto windows = JudgeWindows::forLevel(LevelName::Hard);
  JudgmentRun full;
  full.reset(chart, windows, {AutoMode::FullAuto});
  const auto events = full.advance(4);
  expect(events.size() == 6 && full.advance(4).empty(),
         "judgment events are emitted once, including hold releases");
  expect(full.score().total == 6 && full.score().perfect == 6 &&
             full.combo() == 6,
         "FULL AUTO judges all supported notes including hold release, "
         "excluding bars");
  expect(full.score().value() == 1000000, "FULL AUTO produces full score");
  expect(!full.track(NoteSide::Center)[3].result, "bar markers are not judged");
  AutoPlayOptions options;
  options.mode = AutoMode::LeftAuto;
  JudgmentRun left;
  left.reset(chart, windows, options);
  expect(left.manual(NoteSide::Center) && !left.manual(NoteSide::Left) &&
             left.manual(NoteSide::Right),
         "L AUTO keeps Piano and right side manual");
  left.advance(4);
  expect(left.score().perfect == 2 && left.score().miss == 4,
         "L AUTO only pre-judges the left side");
  options.mode = AutoMode::RightAuto;
  JudgmentRun right;
  right.reset(chart, windows, options);
  right.advance(4);
  expect(right.score().perfect == 1 && right.score().miss == 5,
         "R AUTO only pre-judges the right side");
  options.mode = AutoMode::LeftRightAuto;
  JudgmentRun sideAuto;
  sideAuto.reset(chart, windows, options);
  sideAuto.advance(4);
  expect(sideAuto.score().perfect == 3 && sideAuto.score().miss == 3,
         "LR AUTO pre-judges both sides while Piano stays manual");
  options.mode = AutoMode::LeftAuto;
  JudgmentRun oneFrame, manyFrames;
  oneFrame.reset(chart, windows, options);
  manyFrames.reset(chart, windows, options);
  oneFrame.advance(4);

  for (int i = 0; i <= 400; ++i) {
    manyFrames.advance(i * .01);
  }

  sameRun(oneFrame, manyFrames);

  options.mode = AutoMode::Off;
  JudgmentRun manual;
  manual.reset(chart, windows, options);
  expect(manual.score().total == 6 && manual.combo() == 0,
         "OFF counts all supported notes without pre-judging them");
  const auto tap = [](JudgmentRun &run, const Chart &source, double bars,
                      float x = 960.f, float y = 940.f) {
    PointerFrame pointers;
    pointers.push({{}, PointerFrame::Phase::Down, x, y});
    pointers.push({{}, PointerFrame::Phase::Up, x, y});
    game::MixerState mixer;
    const JudgmentInput input{source, mixer, pointers, .01, 0, 1};
    return run.advance(bars, &input);
  };
  expect(tap(manual, chart, 1 - windows.miss - .001).empty() &&
             !manual.track(NoteSide::Center)[0].result,
         "OFF ignores input before the miss window opens");
  const auto perfectTap = tap(manual, chart, 1);
  expect(perfectTap.size() == 1 &&
             perfectTap.front().result == Judgment::Perfect,
         "a live press emits the tap judgment");
  expect(tap(manual, chart, 1).empty(), "the same note cannot be judged twice");
  const auto goodChain =
      tap(manual, chart,
          static_cast<double>(chart.notesLeft[0].time) + windows.good);
  expect(goodChain.size() == 1 && goodChain.front().result == Judgment::Good &&
             goodChain.front().type == NoteType::Chain,
         "the Mixer receives Good at the inclusive late boundary");
  manual.advance(1.3);
  expect(manual.score().perfect == 1 && manual.score().good == 1 &&
             manual.score().miss == 1,
         "only the unplayed Pad expires as Miss");
  const auto head = tap(manual, chart, 2, 660);
  expect(head.size() == 1 && head.front().type == NoteType::Hold &&
             head.front().result == Judgment::Perfect,
         "a Hold head emits its own judgment");
  const PointerFrame idle;
  game::MixerState mixer;
  const JudgmentInput idleInput{chart, mixer, idle, .1, 0, 1};
  const auto tail = manual.advance(3, &idleInput);
  expect(tail.size() == 2 && tail.front().type == NoteType::Sub &&
             tail.front().result == Judgment::Perfect &&
             tail.back().result == Judgment::Miss,
         "a held tail resolves before timeouts in the same frame");
  manual.seek(0);
  expect(manual.score().perfect == 0 && manual.score().good == 0 &&
             manual.score().miss == 0 && manual.combo() == 0,
         "OFF restart clears every manual judgment");
  JudgmentRun deadline;
  Chart deadlineChart;
  deadlineChart.barPerMin = 45;
  deadlineChart.notes.push_back({dnx::NoteId{0}, NoteType::Tap, 1, 2, 1});
  deadline.reset(deadlineChart, windows, options);
  deadline.advance(1 + windows.miss);
  expect(deadline.score().miss == 0,
         "the original Miss deadline is exclusive at note time + MISS");
  deadline.advance(1 + windows.miss + .001);
  expect(deadline.score().miss == 1,
         "a note past the exclusive deadline resolves as Miss");
  // Both deadlines coincide. The automatic event must not be blocked by
  // the manual lane's exclusive Miss deadline.
  deadlineChart.leftRegion = RegionType::Pad;
  deadlineChart.notesLeft.push_back(
      {NoteId{1}, NoteType::Tap, 1 + windows.miss, 2, 1});
  deadline.reset(deadlineChart, windows, {AutoMode::LeftAuto});
  expect(tap(deadline, deadlineChart, 1 + windows.miss - windows.good, 110, 570)
             .empty(),
         "an early touch cannot consume the automatic Pad note");
  const auto due = deadline.advance(1 + windows.miss);
  expect(due.size() == 1 && due.front().side == NoteSide::Left &&
             due.front().result == Judgment::Perfect &&
             due.front().time == 1 + windows.miss &&
             !deadline.track(NoteSide::Center).front().result,
         "Auto hits exactly on time before a simultaneous Miss deadline");
  deadline.advance(2);
  expect(deadline.score().perfect == 1 && deadline.score().miss == 1 &&
             deadline.combo() == 0,
         "the pending manual note expires only once");

  JudgmentRun holdRelease;
  holdRelease.reset(chart, windows, options);
  tap(holdRelease, chart, 2, 660);
  holdRelease.advance(2.1, &idleInput);
  holdRelease.advance(2.2, &idleInput);
  holdRelease.advance(2.3, &idleInput);
  expect(holdRelease.track(NoteSide::Center)[2].result == Judgment::Miss,
         "a released hold tail can resolve before its own MISS window");
  holdRelease.seek(0);
  tap(holdRelease, chart, 2, 660);
  holdRelease.advance(2.1, &idleInput);
  holdRelease.advance(2.2, &idleInput);
  holdRelease.advance(3 - windows.good, &idleInput);
  expect(!holdRelease.track(NoteSide::Center)[2].result,
         "a released tail stays pending exactly at the Good boundary");
  holdRelease.advance(3 - windows.good + .001, &idleInput);
  expect(holdRelease.track(NoteSide::Center)[2].result == Judgment::Good,
         "a released tail inside the Good window receives Good");
  holdRelease.seek(0);
  tap(holdRelease, chart, 2, 660);
  holdRelease.seek(0);
  holdRelease.advance(3, &idleInput);
  expect(!holdRelease.track(NoteSide::Center)[2].result,
         "seeking clears the active Hold before the tail is reached");
  options.mode = AutoMode::LeftAuto;
  oneFrame.seek(1.5);
  JudgmentRun fresh;
  fresh.reset(chart, windows, options);
  fresh.advance(1.5);
  sameRun(oneFrame, fresh);
  oneFrame.advance(4);
  sameRun(oneFrame, manyFrames);
  chart.leftRegion = chart.rightRegion = RegionType::None;
  full.reset(chart, windows, {AutoMode::FullAuto});
  full.advance(4);
  expect(full.score().total == 3 && !full.track(NoteSide::Left)[0].result,
         "inactive regions do not create judgments");
  Chart failureChart;
  failureChart.barPerMin = 45;

  for (int i = 0; i < 60; ++i) {
    failureChart.notes.push_back(
        {dnx::NoteId{i}, NoteType::Tap, static_cast<float>(i + 1), 2, 1});
  }

  options.mode = AutoMode::Off;
  JudgmentRun bleed, ordinary;
  bleed.reset(failureChart, windows, options, true);
  ordinary.reset(failureChart, windows, options);
  bleed.advance(19.5);
  expect(!bleed.failed() && bleed.health().current == 500,
         "Bleed survives nineteen consecutive misses with 500 health");
  bleed.advance(100);
  ordinary.advance(100);
  expect(bleed.failed() && bleed.health().current == 0 &&
             bleed.score().miss == 20,
         "Bleed stops on the lethal judgment even in a large frame step");
  expect(bleed.score().total == 60 && !bleed.track(NoteSide::Center)[20].result,
         "failure preserves the chart denominator and leaves future notes "
         "unjudged");
  expect(!ordinary.failed() && ordinary.score().miss == 60,
         "zero health without Bleed does not stop judgments");
  bleed.advance(200);
  expect(bleed.score().miss == 20, "failed result remains frozen");
  bleed.seek(0);
  expect(!bleed.failed() && bleed.health().current == Health::baseMaximum &&
             bleed.score().miss == 0,
         "restart clears the failed state and restores health");
  const HealthModifiers modifiers{
      .max = 50, .perfect = 35, .good = -350, .miss = -25};
  bleed.reset(failureChart, windows, options, true, modifiers);
  expect(bleed.health().maximum == 15000 && bleed.health().fraction() == 1,
         "Bleed starts at the character's modified health cap");
  bleed.advance(1.5);
  expect(bleed.health().current == 14625, "Miss uses the damage modifier");
  tap(bleed, failureChart, 2);
  expect(bleed.health().current == 14652,
         "Perfect uses its own healing modifier");
  tap(bleed, failureChart, 3 + windows.good);
  expect(bleed.health().current == 14627 && bleed.score().good == 1,
         "a negative Good multiplier deals damage without changing judgment");
  bleed.seek(0);
  expect(bleed.health().current == 15000,
         "retry keeps the character health cap");
  ordinary.reset(failureChart, windows, options, false, modifiers);
  ordinary.advance(100);
  expect(ordinary.health().current == Health::baseMaximum &&
             ordinary.score().miss == 60,
         "character health is active only in Bleed mode");
  oneFrame.reset(failureChart, windows, options, true);
  manyFrames.reset(failureChart, windows, options, true);

  for (int i = 0; i < 5; ++i) {
    tap(oneFrame, failureChart, i + 1);
    tap(manyFrames, failureChart, i + 1);
  }

  oneFrame.advance(100);

  for (int i = 51; i <= 1000; ++i) {
    manyFrames.advance(i * .1);
  }

  sameRun(oneFrame, manyFrames);
  expect(oneFrame.failed() && oneFrame.score().perfect > 0 &&
             oneFrame.score().value() > 0,
         "failure retains points earned before health reaches zero");
  expect(oneFrame.score().perfect + oneFrame.score().miss <
             oneFrame.score().total,
         "failure does not complete future judgments");

  {
    // 60 barPerMin => 1 bar == 1.0 second, so bar offset equals seconds.
    Chart timingChart;
    timingChart.barPerMin = 60.f;
    timingChart.notes = {
        {NoteId{1}, NoteType::Tap, 1.f, 2.f, 1.f},
        {NoteId{2}, NoteType::Tap, 2.f, 2.f, 1.f},
        {NoteId{3}, NoteType::Tap, 3.f, 2.f, 1.f},
        {NoteId{4}, NoteType::Tap, 4.f, 2.f, 1.f},
        {NoteId{5}, NoteType::Tap, 5.f, 2.f, 1.f},
        {NoteId{6}, NoteType::Hold, 6.f, 2.f, 1.f, NoteId{7}},
        {NoteId{7}, NoteType::Sub, 7.f, 2.f, 1.f},
        {NoteId{8}, NoteType::Hold, 8.f, 2.f, 1.f, NoteId{9}},
        {NoteId{9}, NoteType::Sub, 9.f, 2.f, 1.f},
    };
    const JudgeWindows timingWindows{.060f, .120f, .160f};
    JudgmentRun timingRun;
    timingRun.reset(timingChart, timingWindows, {AutoMode::Off});
    tap(timingRun, timingChart, 1.0 - 0.038); // Perfect within +-40ms (Strict)
    tap(timingRun, timingChart, 2.0 - 0.045); // Perfect fast (< -40ms)
    tap(timingRun, timingChart, 3.0 + 0.050); // Perfect slow (> +40ms)
    tap(timingRun, timingChart, 4.0 - 0.090); // Good fast
    tap(timingRun, timingChart, 5.0 + 0.090); // Good slow
    // Full Hold completion at exact window entry must not count as fast.
    tap(timingRun, timingChart, 6.0);
    PointerFrame held;
    held.push({{}, PointerFrame::Phase::Move, 960.f, 940.f});
    game::MixerState timingMixer;
    const JudgmentInput heldInput{timingChart, timingMixer, held, .01, 0, 1};
    timingRun.advance(6.95, &heldInput);
    // Early Hold release into Good window counts as Good fast.
    tap(timingRun, timingChart, 8.0);
    const PointerFrame released;
    const JudgmentInput releaseInput{timingChart, timingMixer, released,
                                     .01,         0,           1};
    timingRun.advance(8.88, &releaseInput);
    timingRun.advance(8.89, &releaseInput);
    timingRun.advance(8.90, &releaseInput);
    const auto &s = timingRun.score();
    expect(s.perfect == 6 && s.perfectFast == 1 && s.perfectSlow == 1 &&
               s.good == 3 && s.goodFast == 2 && s.goodSlow == 1,
           "fast/slow counts apply +-40ms Strict threshold to Perfect and full "
           "offset to Good without flagging held tails");
  }
  std::println("AUTO judgment checks passed");
  return 0;
}
