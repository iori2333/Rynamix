#include <algorithm>

#include <dnx/chart.h>
#include <dnx/platform.h>
#include <dnx/tests/test.h>
#include "test_assets.h"

int testMain() {
  dnx::platform::initialize();
  test::mountAssets();

  const auto library = dnx::loadLibrary(test::catalog);
  expect(!library.songs.empty(), "The test catalog contains songs");
  const auto &song = library.songs.front();
  expect(!song.charts.empty(), "The fixture contains a chart");
  const auto chart =
      dnx::loadChart(library.resolve(song, song.charts.back().file));

  for (const auto *list : {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
    check(std::ranges::is_sorted(*list, {}, &dnx::Note::time),
          "Note lists must be chronological");
    for (const auto &note : *list) {
      if (note.type != dnx::NoteType::Hold) {
        continue;
      }
      const auto tail = std::ranges::find(*list, note.subId, &dnx::Note::id);
      check(tail != list->end(), "Hold tail id must resolve");
      check(tail->time >= note.time, "Hold tail must follow its head");
      check(tail->type == dnx::NoteType::Sub, "Hold tail must be SUB");
    }
  }

  expect(chart.notes.size() == 3 &&
             chart.notes[1].type == dnx::NoteType::Hold &&
             chart.notes[2].type == dnx::NoteType::Sub &&
             chart.notesLeft.size() == 1 && chart.notesRight.size() == 1,
         "Fixture loads a linked Hold and both side tracks");
  return 0;
}
