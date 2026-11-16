#include "dnx/music_package.h"
#include <print>
#include <stdexcept>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
} // namespace
int main() try {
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
  auto song = readSongEntry(data, 0);
  data.erase("defaultOrder");
  expect(readSongEntry(data, 0).defaultOrder ==
             std::numeric_limits<double>::max(),
         "an omitted order is represented by the maximum value");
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
  song = readSongEntry(data, 0);
  expect(song.charts[2].media.cover == "shared.png",
         "a single array entry also represents one shared value");
  data["audio"] = {"too.ogg", "short.ogg"};
  bool rejected = false;
  try {
    (void)readSongEntry(data, 0);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  expect(rejected, "multiple values must match the chart count");
  std::println("shared and per-chart media parsing checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "chart media checks failed: {}", error.what());
  return 1;
}
