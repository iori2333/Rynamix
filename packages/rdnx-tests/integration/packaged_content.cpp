#include "dnx/chart.h"
#include <algorithm>
#include <print>

#include "test.h"

int testMain(int, char **) {

  const auto library = dnx::loadLibrary(dnx::ResourceId("packages/index.json"));
  const auto songCount = library.songs.size();
  check(songCount > 0,
        "The built-in chart corpus must contain at least one song");
  const auto sampleCount = std::min<std::size_t>(3, songCount);
  for (std::size_t sample = 0; sample < sampleCount; ++sample) {
    const auto index =
        sampleCount == 1 ? 0 : sample * (songCount - 1) / (sampleCount - 1);
    const auto &song = library.songs[index];
    if (song.charts.empty()) {
      throw std::runtime_error(
          std::format("Chart corpus sample '{}' has no charts", song.name));
    }
    const auto chart =
        dnx::loadChart(library.resolve(song, song.charts.back().file));
    for (const auto *list :
         {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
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
  }
  std::println("Checked {} representative charts and their hold references",
               sampleCount);

  return 0;
}
