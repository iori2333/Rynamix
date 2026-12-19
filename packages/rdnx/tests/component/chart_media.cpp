#include <print>
#include <stdexcept>

#include <dnx/chart.h>
#include <dnx/library_selection.h>
#include <dnx/music_package.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  constexpr std::string_view chartJson = R"({
    "song":"Sample","songId":"s1","mapId":"m1","difficulty":"NORMAL","level":5,
    "barPerMin":60,"timeOffset":0,"leftRegion":1,"rightRegion":2,
    "notes":[{"m_id":0,"m_type":0,"m_time":0.5,"m_position":2,"m_width":1,"m_subId":-1}],
    "notesLeft":[{"m_id":1,"m_type":1,"m_time":1.0,"m_position":1,"m_width":1,"m_subId":-1}],
    "notesRight":[
      {"m_id":2,"m_type":2,"m_time":1.5,"m_position":2,"m_width":1,"m_subId":3},
      {"m_id":3,"m_type":3,"m_time":2.0,"m_position":2,"m_width":1,"m_subId":-1}]
  })";
  const auto parsed = parseChart(
      std::span(reinterpret_cast<const std::uint8_t *>(chartJson.data()),
                chartJson.size()));
  expect(parsed.notes.size() == 1 && parsed.notesLeft.size() == 1 &&
             parsed.notesRight.size() == 2 &&
             parsed.notesRight.front().subId == NoteId{3},
         "parseChart decodes center, side and Hold/Sub notes");

  nlohmann::json data{{"formatVersion", 1},
                      {"id", "test"},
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

  {
    auto invalid = data;
    invalid["charts"] = nlohmann::json::array();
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

  for (const auto &invalid : nlohmann::json::parse(
           R"(["old.mp4",{"file":"a","loop":{"start":2,"end":2}}])")) {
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
