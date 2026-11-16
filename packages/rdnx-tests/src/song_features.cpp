#include "dnx/chart_modifiers.h"
#include "dnx/note_geometry.h"
#include "dnx/song_order.h"
#include <array>
#include <cmath>
#include <print>
#include <stdexcept>

void expect(bool value, const char *message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}
int main() try {
  using namespace dnx;
  Library library;
  auto song = [&](const char *name, const char *author, double duration,
                  int original) {
    SongEntry value;
    value.name = name;
    value.author = author;
    value.duration = duration;
    value.defaultOrder = original;
    library.songs.push_back(std::move(value));
  };
  song("zulu", "Beta", 180, 2);
  song("alpha", "Zulu", 120, 0);
  song("Beta", "alpha", 60, 3);
  song("ALPHA", "alpha", 120, 1);
  for (const auto &[mode, expected] :
       std::array{std::pair{SongOrder::Dynamix, std::vector{1, 3, 0, 2}},
                  std::pair{SongOrder::Title, std::vector{1, 3, 2, 0}},
                  std::pair{SongOrder::Author, std::vector{3, 2, 0, 1}},
                  std::pair{SongOrder::Duration, std::vector{2, 1, 3, 0}}}) {
    std::vector order{0, 1, 2, 3};
    sortSongs(order, library, mode);
    expect(
        order == expected,
        "song ordering follows the selected key and deterministic tie order");
    sortSongs(order, library, mode, false);
    const std::vector<int> reversed(expected.rbegin(), expected.rend());
    expect(order == reversed,
           "selecting reverse order reverses each sorting mode");
  }
  song("Äther", "Artist", 90, 7);
  song("äTHER", "Artist", 90, 5);
  std::vector unicode{4, 5};
  sortSongs(unicode, library, SongOrder::Title);
  expect(unicode == std::vector{5, 4},
         "alphabetical sorting uses Unicode case folding");
  Chart source;
  source.notes = {{0, NoteType::Hold, 1, 1, 2, 1},
                  {1, NoteType::Sub, 2, .4f, 1.6f, -1}};
  source.notesLeft = {{2, NoteType::Chain, 1, 2, 1.5f, -1}};
  source.notesRight = {{3, NoteType::Tap, 1, 3, 1, -1}};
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
  expect(nextNarrow(nextNarrow(nextNarrow(NarrowMode::Off))) == NarrowMode::Off,
         "Narrow cycles Off, 75%, 50%, Off");
  std::println("song sort and Narrow checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "song feature check failed: {}", error.what());
  return 1;
}
