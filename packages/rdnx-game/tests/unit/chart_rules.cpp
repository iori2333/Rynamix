#include <dnx/game/chart_rules.h>
#include <dnx/game/geometry.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  Chart source;
  source.notes = {{dnx::NoteId{0}, NoteType::Hold, 1, 1, 2, dnx::NoteId{1}},
                  {dnx::NoteId{1}, NoteType::Sub, 2, .4f, 1.6f}};
  source.notesLeft = {{dnx::NoteId{2}, NoteType::Chain, 1, 2, 1.5f}};
  source.notesRight = {{dnx::NoteId{3}, NoteType::Tap, 1, 3, 1}};

  for (auto mode :
       {NarrowMode::Off, NarrowMode::Percent75, NarrowMode::Percent50}) {
    auto chart = source;
    applyNarrow(chart, mode);
    const float ratio = static_cast<int>(mode) / 100.f;
    const std::array<const std::vector<Note> *, 3> before{
        &source.notes, &source.notesLeft, &source.notesRight};
    const std::array<const std::vector<Note> *, 3> after{
        &chart.notes, &chart.notesLeft, &chart.notesRight};
    for (std::size_t track = 0; track < before.size(); ++track) {
      for (std::size_t i = 0; i < before[track]->size(); ++i) {
        const auto &a = before[track]->at(i);
        const auto &b = after[track]->at(i);
        expect(std::abs(b.width - a.width * ratio) < .0001,
               "Narrow scales all supported tracks and hold releases");
        expect(std::abs((a.position + a.width / 2) -
                        (b.position + b.width / 2)) < .0001,
               "Narrow preserves every note center");
        expect(a.id == b.id && a.time == b.time && a.type == b.type &&
                   a.subId == b.subId,
               "Narrow preserves timing, note types and hold linkage");
      }
    }
    expect(std::abs(mixerNoteCenter(source.notesLeft[0]) -
                    mixerNoteCenter(chart.notesLeft[0])) < .0001,
           "Mixer slider target stays centered under Narrow");
  }

  source.notes[0].width = -2;
  source.difficulty = "BASIC";
  source.barPerMin = 60;
  source =
      prepareChart(source, {true, NarrowMode::Percent50, JudgeMode::Default})
          .chart;
  near(source.notes[0].position, 5.5, .0001,
       "Mirror then Narrow keeps signed center");
  near(source.notes[0].width, -1, .0001,
       "Negative widths keep their direction");
  expect(source.notesLeft.front().type == NoteType::Tap &&
             source.notesRight.front().type == NoteType::Chain,
         "Mirror swaps side tracks");
  return 0;
}
