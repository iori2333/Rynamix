#include "dnx/judgment.h"
#include <print>
#include <stdexcept>
#include <tuple>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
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
int main() try {
  using namespace dnx;
  Score rounded;
  rounded.total = 7;
  rounded.good = 3;
  rounded.comboPeak = 1;
  expect(rounded.value() == 247999,
         "score truncates base and Good contributions separately, matching "
         "set_m_score");
  for (const auto &[threshold, lower, upper] :
       std::array{std::tuple{400000, 'F', 'E'}, std::tuple{500000, 'E', 'D'},
                  std::tuple{600000, 'D', 'C'}, std::tuple{700000, 'C', 'B'},
                  std::tuple{800000, 'B', 'A'}, std::tuple{900000, 'A', 'S'},
                  std::tuple{950000, 'S', 'X'}, std::tuple{980000, 'X', 'Y'},
                  std::tuple{999999, 'Y', 'O'}}) {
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
  chart.notes = {{0, NoteType::Tap, 1, 2, 1, -1},
                 {1, NoteType::Hold, 2, 1, 1, 2},
                 {2, NoteType::Sub, 3, 1, 1, -1},
                 {3, NoteType::Bar, 4, 0, 0, -1}};
  chart.notesLeft = {{10, NoteType::Chain, 1.05f, 2, 1, -1},
                     {11, NoteType::Tap, 2.05f, 2, 1, -1}};
  chart.notesRight = {{20, NoteType::Tap, 1.1f, 2, 1, -1}};
  const auto windows = JudgeWindows::forLevel(LevelName::Hard);
  JudgmentRun full;
  full.reset(chart, windows, {});
  full.advance(4);
  expect(full.score().total == 6 && full.score().perfect == 6 &&
             full.combo() == 6,
         "FULL AUTO judges all supported notes including hold release, "
         "excluding bars");
  expect(full.score().value() == 1000000, "FULL AUTO produces full score");
  expect(!full.track(NoteSide::Center)[3].result, "bar markers are not judged");
  AutoPlayOptions options;
  options.mode = AutoMode::Test;
  options.testWeights = {0, 1, 0};
  JudgmentRun good;
  good.reset(chart, windows, options);
  good.advance(4);
  expect(good.score().good == 6 && good.combo() == 6 &&
             good.score().value() == 632000,
         "TEST Good updates score and preserves combo");
  expect(good.score().worstJudgment() == Judgment::Good,
         "TEST Good drives the green pulse state");
  expect(good.track(NoteSide::Center)[1].result == Judgment::Good &&
             good.track(NoteSide::Center)[2].result == Judgment::Good,
         "TEST covers hold head and release");
  options.testWeights = {0, 0, 1};
  JudgmentRun miss;
  miss.reset(chart, windows, options);
  miss.advance(1.1);
  expect(miss.score().miss == 0,
         "Miss waits for the chart difficulty's miss deadline");
  miss.advance(1.16);
  expect(miss.score().miss == 1,
         "Miss deadline resolves the pending note once");
  miss.advance(4);
  miss.advance(4);
  expect(miss.score().miss == 6 && miss.combo() == 0 &&
             miss.health().current == 4000,
         "TEST Miss resets combo, deducts health, and is never applied twice");
  expect(miss.score().worstJudgment() == Judgment::Miss,
         "TEST Miss switches off the pulse");
  options.testWeights = {40, 40, 20};
  options.testSeed = 1234;
  JudgmentRun oneFrame, manyFrames;
  oneFrame.reset(chart, windows, options);
  manyFrames.reset(chart, windows, options);
  oneFrame.advance(4);
  for (int i = 0; i <= 400; ++i) {
    manyFrames.advance(i * .01);
  }
  sameRun(oneFrame, manyFrames);
  oneFrame.seek(1.5);
  JudgmentRun fresh;
  fresh.reset(chart, windows, options);
  fresh.advance(1.5);
  sameRun(oneFrame, fresh);
  oneFrame.advance(4);
  sameRun(oneFrame, manyFrames);
  chart.leftRegion = chart.rightRegion = RegionType::None;
  full.reset(chart, windows, {});
  full.advance(4);
  expect(full.score().total == 3 && !full.track(NoteSide::Left)[0].result,
         "inactive regions do not create judgments");
  Chart failureChart;
  failureChart.barPerMin = 45;
  for (int i = 0; i < 60; ++i) {
    failureChart.notes.push_back(
        {i, NoteType::Tap, static_cast<float>(i + 1), 2, 1, -1});
  }
  options.testWeights = {0, 0, 1};
  JudgmentRun bleed, ordinary;
  bleed.reset(failureChart, windows, options, true);
  ordinary.reset(failureChart, windows, options);
  bleed.advance(100);
  ordinary.advance(100);
  expect(bleed.failed() && bleed.health().current == 0 &&
             bleed.score().miss == 10,
         "Bleed stops on the lethal judgment even in a large frame step");
  expect(bleed.score().total == 60 && !bleed.track(NoteSide::Center)[10].result,
         "failure preserves the chart denominator and leaves future notes "
         "unjudged");
  expect(!ordinary.failed() && ordinary.score().miss == 60,
         "zero health without Bleed does not stop judgments");
  bleed.advance(200);
  expect(bleed.score().miss == 10, "failed result remains frozen");
  bleed.seek(0);
  expect(!bleed.failed() && bleed.health().current == Health::maximum &&
             bleed.score().miss == 0,
         "restart clears the failed state and restores health");
  options.testWeights = {20, 0, 80};
  options.testSeed = 42;
  oneFrame.reset(failureChart, windows, options, true);
  manyFrames.reset(failureChart, windows, options, true);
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
  oneFrame.preview(DevelopmentResult::AllPerfect);
  expect(oneFrame.score().value() == 1000000 && !oneFrame.failed(),
         "All Perfect developer preset uses the real scoring rules");
  oneFrame.preview(DevelopmentResult::FullCombo);
  expect(oneFrame.score().good == 1 && oneFrame.score().comboPeak == 60,
         "Full Combo preset preserves a complete combo with Good");
  oneFrame.preview(DevelopmentResult::Cleared);
  expect(oneFrame.score().miss == 1 && !oneFrame.failed(),
         "Cleared preset contains a Miss without failure");
  oneFrame.preview(DevelopmentResult::Failed);
  expect(oneFrame.failed() && oneFrame.score().perfect == 5 &&
             oneFrame.score().miss == 10 && oneFrame.score().value() > 0,
         "Failed preset keeps a partial earned score");
  std::println("FULL AUTO / TEST judgment checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "Judgment check failed: {}", error.what());
  return 1;
}
