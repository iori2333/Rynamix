#include <print>
#include <stdexcept>

#include <dnx/library_selection.h>
#include <dnx/music_package.h>
#include <dnx/platform.h>
#include <dnx/tests/test.h>

namespace {} // namespace

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  nlohmann::json data{{"id", "test"},
                      {"name", "Test"},
                      {"author", "Artist"},
                      {"genre", "Genre"},
                      {"defaultOrder", 7},
                      {"cover", "common.png"},
                      {"audio", "common.ogg"},
                      {"preview", "preview.ogg"},
                      {"bpm", 120},
                      {"duration", 90},
                      {"charts",
                       {{{"file", "a.json"},
                         {"id", "a"},
                         {"difficulty", "BASIC"},
                         {"level", 1}},
                        {{"file", "b.json"},
                         {"id", "b"},
                         {"difficulty", "NORMAL"},
                         {"level", 2}},
                        {{"file", "c.json"},
                         {"id", "c"},
                         {"difficulty", "HARD"},
                         {"level", 3}}}}};

  for (const auto &charts : {nlohmann::json::array(), nlohmann::json(nullptr),
                             nlohmann::json{{"a", data["charts"][0]}}}) {
    auto invalid = data;
    invalid["charts"] = charts;
    bool rejected = false;
    try {
      (void)readSongEntry(invalid, 0);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected, "songs require a non-empty chart array");
  }

  auto song = readSongEntry(data, 0);
  expect(!song.hasBga, "a song without a BGA declaration is excluded");
  const auto basic = song.charts.front().difficulty;
  data["charts"][0]["difficulty"] = "CASUAL";
  expect(readSongEntry(data, 0).charts.front().difficulty == basic &&
             difficultyDisplayName(basic) == "Casual" &&
             difficultyDisplayName("CASUAL") == "Casual",
         "Basic and Casual share the same difficulty and display name");
  data["bga"] = nullptr;
  song = readSongEntry(data, 0);
  expect(song.hasBga && !song.charts[0].media.bga &&
             matchesMusicFilter(song, {}, MusicFilter::Bga, {}),
         "an unconverted BGA is classified using metadata alone");
  data.erase("bga");
  data.erase("defaultOrder");
  data["defaultOrder"] = 7.5;
  expect(readSongEntry(data, 0).defaultOrder == 7.5,
         "a declared numeric order participates without truncation");
  expect(song.charts[2].media.audio == "common.ogg" &&
             song.charts[1].media.duration == 90,
         "scalar media values are shared by all charts");
  data["audio"] = {"a.ogg", "b.ogg", "c.ogg"};
  data["cover"] = {"a.png", "b.png", "c.png"};
  data["preview"] = {"pa.ogg", "pb.ogg", "pc.ogg"};
  data["bpm"] = {100, 150, 200};
  data["duration"] = {60, 90, 120};
  song = readSongEntry(data, 0);
  const auto &normal = song.charts[1].media;
  expect(normal.audio == "b.ogg" && normal.cover == "b.png" &&
             normal.preview == "pb.ogg" && normal.bpm == 150 &&
             normal.duration == 90,
         "all five media fields select values by chart index");
  data["cover"] = {"shared.png"};
  data["bga"] = {{"file", "package:bga/shared.mp4"},
                 {"loop", {{"start", 0}, {"end", 1.25}}}};
  song = readSongEntry(data, 0);
  expect(song.charts[2].media.bga->loop == render::VideoLoop{0, 1.25},
         "shared loop retains fractional seconds");

  for (
      const auto &invalid : nlohmann::json::parse(
          R"(["old.mp4",{"file":""},{"file":"a","loop":{}},{"file":"a","loop":{"start":-1,"end":2}},{"file":"a","loop":{"start":2,"end":2}}])")) {
    data["bga"] = invalid;
    bool rejected = false;
    try {
      (void)readSongEntry(data, 0);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected, "invalid BGA reference rejected");
  }

  data["bga"] = nlohmann::json::parse(
      R"([{"file":"bga/basic.webm"},null,{"file":"bga/hard.mov","loop":{"start":1,"end":3}}])");
  song = readSongEntry(data, 0);
  expect(song.charts[2].media.cover == "shared.png",
         "a single array entry also represents one shared value");
  expect(!song.charts[0].media.bga->loop &&
             song.charts[0].media.bga->file == "bga/basic.webm" &&
             !song.charts[1].media.bga &&
             song.charts[2].media.bga->loop == render::VideoLoop{1, 3} &&
             song.charts[2].media.bga->file == "bga/hard.mov",
         "each difficulty may select a BGA or retain its static cover");
  expect(song.hasBga, "playable BGA declarations also enter the BGA filter");
  LibrarySelection selection;
  selection.filter = MusicFilter::Bga;
  expect(nlohmann::json(selection).get<LibrarySelection>() == selection,
         "the BGA category persists with the library selection");
  data["audio"] = {"too.ogg", "short.ogg"};
  bool rejected = false;

  try {
    (void)readSongEntry(data, 0);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }

  expect(rejected, "multiple values must match the chart count");
  std::println("shared and per-chart media parsing checks passed");
  return 0;
}
