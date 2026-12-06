#include "dnx/chart.h"
#include "dnx/judgment.h"
#include "dnx/layout.h"
#include "dnx/note_geometry.h"
#include <cmath>
#include <print>

#include "test.h"

int testMain(int, char **) {

  using enum dnx::NoteType;
  dnx::Chart chart;
  chart.leftRegion = chart.rightRegion = dnx::RegionType::Pad;
  chart.notes = {
      {dnx::NoteId{0}, Tap, 1, 0, 1},      {dnx::NoteId{1}, Tap, 1, 4, 1},
      {dnx::NoteId{2}, Tap, 1, 2, 1},      {dnx::NoteId{3}, Chain, 4, 3, 1},
      {dnx::NoteId{4}, Tap, 5.001f, 1, 1}, {dnx::NoteId{5}, Sub, 6, 0, 1}};
  chart.notesLeft = {{dnx::NoteId{0}, Tap, 1, 4},  {dnx::NoteId{1}, Hold, 2, 0},
                     {dnx::NoteId{2}, Chain, 3},   {dnx::NoteId{3}, Tap, 4},
                     {dnx::NoteId{4}, Tap, 5},     {dnx::NoteId{5}, Tap, 6},
                     {dnx::NoteId{6}, Hold, 1, 1}, {dnx::NoteId{7}, Tap, 2, 3}};
  chart.notesRight = {
      {dnx::NoteId{0}, Tap, 1, 1}, {dnx::NoteId{1}, Tap, 2, 3, .5f},
      {dnx::NoteId{2}, Tap, 3},    {dnx::NoteId{3}, Chain, 4},
      {dnx::NoteId{4}, Sub, 5},    {dnx::NoteId{5}, Tap, 2, 2, 2}};
  const auto [bottom, left, right] = dnx::chordHighlights(chart);
  check(bottom == std::vector<std::uint8_t>{1, 1, 0, 0, 0, 0},
        "Each side highlights only the nearest simultaneous bottom head");
  check(left == std::vector<std::uint8_t>{1, 0, 0, 0, 0, 0, 0, 1} &&
            right == std::vector<std::uint8_t>{1, 0, 0, 0, 0, 1},
        "Each side chooses the head whose upper edge is highest");
  chart.rightRegion = dnx::RegionType::None;
  const auto oneSide = dnx::chordHighlights(chart);
  check(!oneSide[0][1] && !oneSide[1][7] && oneSide[1][0] && oneSide[2].empty(),
        "One active side still chooses its highest head for a bottom chord");

  return 0;
}
