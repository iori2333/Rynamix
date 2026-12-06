#include "dnx/chart.h"
#include "dnx/judgment.h"
#include "dnx/layout.h"
#include "dnx/note_geometry.h"
#include <cmath>
#include <print>

#include "test.h"

int testMain(int, char **) {

  const std::vector<dnx::Note> mixerNotes{
      {dnx::NoteId{0}, dnx::NoteType::Chain, 1.f, 4.f, 1.f}};
  near(dnx::mixerSliderStep(0, mixerNotes, .5, 1.0 / 60), 0, .001,
       "Mixer must wait for its approach window");
  const auto approaching = dnx::mixerSliderStep(0, mixerNotes, .8, 1.0 / 60);
  expect(approaching > 0 &&
             approaching < dnx::mixerNoteCenter(mixerNotes.front()),
         "approach moves toward the next note without overshooting");
  near(dnx::mixerSliderStep(123, mixerNotes, 2, 1.0 / 60), 123, .001,
       "Mixer must retain position after the last note");
  dnx::Chart chart;
  chart.barPerMin = 48.75f;
  chart.timeOffset = -.018f;
  near(dnx::chartBars(2, chart), 1.607, .00001, "Offset must be added in bars");
  near(dnx::audioSeconds(dnx::chartBars(2, chart), chart), 2, .00001,
       "Seek must invert the chart clock");

  return 0;
}
