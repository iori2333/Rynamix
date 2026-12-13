#include <array>
#include <cmath>
#include <print>
#include <stdexcept>

#include <dnx/chart_modifiers.h>
#include <dnx/song_order.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  Library library;
  auto song = [&](const char *name, const char *author, double duration,
                  int original) {
    SongEntry value;
    value.name = name;
    value.author = author;
    value.charts.resize(1);
    value.charts.front().media.duration = duration;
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
  Library optional;
  optional.packages = {{"pack.a", "A", "", "1", {}, true},
                       {"pack.b", "B", "", "1", {}, false}};

  for (const auto id : {"b", "a", "c", "a"}) {
    SongEntry entry;
    entry.id = id;
    optional.songs.push_back(entry);
  }

  optional.songs[1].defaultOrder = optional.songs[3].defaultOrder = 4;
  optional.songs[3].packageIndex = 1;
  std::vector<int> sparse{0, 1, 2, 3};
  sortSongs(sparse, optional, SongOrder::Dynamix);
  expect(
      sparse == std::vector{1, 3, 0, 2},
      "declared orders precede omitted orders, with song and package ID ties");
  sortSongs(sparse, optional, SongOrder::Dynamix, false);
  expect(sparse == std::vector{2, 0, 3, 1},
         "descending order reverses order, song ID and package ID comparisons");
  expect(nextNarrow(nextNarrow(nextNarrow(NarrowMode::Off))) == NarrowMode::Off,
         "Narrow cycles Off, 75%, 50%, Off");
  std::println("song sort and Narrow checks passed");
  return 0;
}
