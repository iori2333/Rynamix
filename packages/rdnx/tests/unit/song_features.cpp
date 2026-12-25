#include <array>
#include <print>

#include <dnx/content_order.h>
#include <dnx/song_order.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  Library library;
  library.packages = {{"pack.a", "Pack A", "", "1", {}, true}};
  auto song = [&](const char *name, const char *author, double duration,
                  std::size_t orderInPackage) {
    SongEntry value;
    value.name = name;
    value.author = author;
    value.packageIndex = 0;
    value.orderInPackage = orderInPackage;
    value.charts.resize(1);
    value.charts.front().media.duration = duration;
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

  // Package order + in-package order + separate standalone song order.
  Library grouped;
  grouped.packages = {{"pack.a", "A", "", "1", {}, true},
                      {"pack.b", "B", "", "1", {}, false}};
  auto addPackSong = [&](std::size_t pkg, std::size_t idx, const char *id) {
    SongEntry entry;
    entry.id = entry.name = id;
    entry.packageIndex = pkg;
    entry.orderInPackage = idx;
    grouped.songs.push_back(std::move(entry));
  };
  auto addSingle = [&](const char *root, const char *id, const char *name) {
    SongEntry entry;
    entry.id = id;
    entry.name = name;
    entry.resourceRoot = ResourceId(root);
    grouped.songs.push_back(std::move(entry));
  };
  addPackSong(0, 0, "a0");
  addPackSong(0, 1, "a1");
  addPackSong(1, 0, "b0");
  addSingle("single.one", "s1", "One");
  addSingle("single.two", "s2", "Two");

  std::vector<int> custom{0, 1, 2, 3, 4};
  const std::vector<std::string> pkgOrder{"pack.b", "missing.pkg", "pack.a"};
  const std::vector<std::string> singleOrder{"single.two", "single.one"};
  sortSongs(custom, grouped, SongOrder::Dynamix, true, {pkgOrder, singleOrder});
  expect(custom == std::vector{2, 0, 1, 4, 3},
         "packages follow user order with in-package order; singles follow "
         "separate user order after packages");

  std::vector<std::string> ids{"a", "b", "c", "d"};
  expect(moveOrder(ids, 3, 1) &&
             ids == std::vector<std::string>{"a", "d", "b", "c"},
         "moveOrder shifts dragged element upward cleanly");
  expect(moveOrder(ids, 0, 2) &&
             ids == std::vector<std::string>{"d", "b", "a", "c"},
         "moveOrder shifts dragged element downward cleanly");
  expect(!moveOrder(ids, 1, 1) && !moveOrder(ids, 9, 0),
         "moveOrder ignores no-op and out-of-range moves");
  std::println("song sort checks passed");
  return 0;
}
