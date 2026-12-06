#include "dnx/judgment.h"
#include "dnx/note_geometry.h"
#include "test.h"
#include <cmath>
#include <print>
#include <stdexcept>
#include <tuple>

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
int testMain(int, char **) {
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
  expect(pianoHitRegion(-750.f, -940.f) && pianoHitRegion(750.f, 260.f) &&
             pianoHitRegion(960.f, -240.f) && !pianoHitRegion(961.f, -240.f),
         "Piano uses the two serialized hit bounds");
  expect(sideHitRegion(RegionType::Pad, NoteSide::Right, 610.f, -540.f) &&
             sideHitRegion(RegionType::Pad, NoteSide::Left, -610.f, 540.f) &&
             !sideHitRegion(RegionType::Pad, NoteSide::Right, 609.f, 0.f),
         "Pad uses the serialized side hit bounds");
  expect(sideHitRegion(RegionType::Mixer, NoteSide::Right, 680.f, 540.f) &&
             sideHitRegion(RegionType::Mixer, NoteSide::Left, -680.f, -540.f),
         "Mixer uses the serialized side hit bounds");
  expect(near(pianoTouchRectX(0.f, 0.f, 1500.f), 2.2f) &&
             near(sideTouchRectX(0.f, 0.f), 2.4083333f) &&
             near(mixerTouchRectX(0.f), 1.9444444f),
         "touch rectangles use the original region formulas");
  expect(clampMixerSliderY(-999.f) == -305.f &&
             clampMixerSliderY(999.f) == 305.f,
         "Mixer slider uses the original ±305 bounds");
  const Note overlapNote{dnx::NoteId{0}, NoteType::Tap, 1, 2, 1};
  expect(touchRectOverlapsNote(overlapNote, 1.9f, .6f) &&
             touchRectOverlapsNote(overlapNote, 2.5f, .6f) &&
             !touchRectOverlapsNote(overlapNote, 3.1f, .6f),
         "note matching uses strict touch-rectangle overlap");
  for (const auto level :
       {LevelName::Basic, LevelName::Normal, LevelName::Hard}) {
    const auto base = JudgeWindows::forLevel(level);
    for (const auto &[barPerMin, bounded] :
         std::array{std::pair{24.f, 30.f}, std::pair{30.f, 30.f},
                    std::pair{38.75f, 38.75f}, std::pair{40.f, 40.f},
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
  full.advance(4);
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
  const auto earlyTap =
      manual.judge(NoteSide::Center, 0, 1 - windows.miss - .001);
  expect(!earlyTap && !manual.track(NoteSide::Center)[0].result,
         "OFF ignores input before the miss window opens");
  const auto perfectTap = manual.judge(NoteSide::Center, 0, 1);
  const auto perfectHold = manual.judge(NoteSide::Center, 1, 2);
  const auto perfectRelease = manual.judge(NoteSide::Center, 2, 3);
  const auto goodChain =
      manual.judge(NoteSide::Left, 0,
                   static_cast<double>(chart.notesLeft[0].time) + windows.good);
  expect(perfectTap && perfectTap->result == Judgment::Perfect && perfectHold &&
             perfectHold->result == Judgment::Perfect && perfectRelease &&
             perfectRelease->result == Judgment::Perfect && goodChain &&
             goodChain->result == Judgment::Good,
         "OFF judges immediate pointer input with the original windows");
  expect(!manual.judge(NoteSide::Center, 0, 1),
         "OFF never judges the same note twice");
  manual.advance(1.3);
  expect(manual.score().perfect == 3 && manual.score().good == 1 &&
             manual.score().miss == 1,
         "OFF resolves expired notes as Miss once");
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
  JudgmentRun holdRelease;
  holdRelease.reset(chart, windows, options);
  expect(holdRelease.judge(NoteSide::Center, 1, 2, Judgment::Perfect) &&
             holdRelease.judge(NoteSide::Center, 2, 2.1, Judgment::Miss),
         "a released hold tail can resolve before its own MISS window");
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
  bleed.judge(NoteSide::Center, 0, 1, Judgment::Miss);
  expect(bleed.health().current == 14625, "Miss uses the damage modifier");
  bleed.judge(NoteSide::Center, 1, 2, Judgment::Perfect);
  expect(bleed.health().current == 14652,
         "Perfect uses its own healing modifier");
  bleed.judge(NoteSide::Center, 2, 3, Judgment::Good);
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
  bleed.reset(failureChart, windows, options, true,
              {.max = -99, .good = -2600});
  bleed.judge(NoteSide::Center, 0, 1, Judgment::Good);
  expect(bleed.failed() && bleed.score().good == 1,
         "a Good with negative healing can end a Bleed run");
  oneFrame.reset(failureChart, windows, options, true);
  manyFrames.reset(failureChart, windows, options, true);
  for (int i = 0; i < 5; ++i) {
    oneFrame.judge(NoteSide::Center, static_cast<std::size_t>(i), i + 1,
                   Judgment::Perfect);
    manyFrames.judge(NoteSide::Center, static_cast<std::size_t>(i), i + 1,
                     Judgment::Perfect);
  }
  for (int i = 5; i < 15; ++i) {
    oneFrame.judge(NoteSide::Center, static_cast<std::size_t>(i), i + 1,
                   Judgment::Miss);
    manyFrames.judge(NoteSide::Center, static_cast<std::size_t>(i), i + 1,
                     Judgment::Miss);
  }
  oneFrame.advance(100);
  for (int i = 0; i <= 1000; ++i) {
    manyFrames.advance(i * .1);
  }
  sameRun(oneFrame, manyFrames);
  expect(oneFrame.failed() && oneFrame.score().perfect > 0 &&
             oneFrame.score().value() > 0,
         "failure retains points earned before health reaches zero");
  expect(oneFrame.score().perfect + oneFrame.score().miss <
             oneFrame.score().total,
         "failure does not complete future judgments");
  std::println("AUTO judgment checks passed");
  {
    Chart chart;
    chart.leftRegion = RegionType::Mixer;
    chart.rightRegion = RegionType::Pad;
    chart.notes = {{dnx::NoteId{0}, NoteType::Tap, 1, 2, 1},
                   {dnx::NoteId{1}, NoteType::Hold, 2, 2, 1, dnx::NoteId{2}},
                   {dnx::NoteId{2}, NoteType::Sub, 3, 2, 1}};
    chart.notesLeft = {{dnx::NoteId{3}, NoteType::Chain, 1, 2, 1}};
    chart.notesRight = {{dnx::NoteId{4}, NoteType::Tap, 1, 2, 1}};
    JudgmentRun run;
    run.reset(chart, JudgeWindows::forLevel(LevelName::Hard),
              {AutoMode::FullAuto});
    const auto chord = run.advance(1);
    expect(chord.size() == 3,
           "new judgment events include simultaneous notes across all tracks");
    expect(run.advance(1).empty(), "a consumed judgment is not sounded again");
    expect(run.advance(2).front().type == NoteType::Hold,
           "hold press is reported separately");
    expect(run.advance(3).front().type == NoteType::Sub,
           "hold release can be excluded from press sounds");
    run.seek(2.5);
    expect(run.advance(2.5).empty(),
           "seeking reconstructs past judgments without replaying them");
  }
  return 0;
}
