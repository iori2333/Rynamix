#include "dnx/audio.h"
#include "dnx/calibration.h"
#include "dnx/chart.h"
#include "dnx/json.h"
#include "dnx/layout.h"
#include "dnx/music_package.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/resources.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <format>
#include <fstream>
#include <print>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string_view>

namespace {
void check(bool result, const char *message) {
  if (!result) {
    throw std::runtime_error(message);
  }
}
void near(double actual, double expected, double tolerance,
          const char *message) {
  check(std::abs(actual - expected) < tolerance, message);
}
void chordHighlights() {
  using enum dnx::NoteType;
  dnx::Chart chart;
  chart.leftRegion = chart.rightRegion = dnx::RegionType::Pad;
  chart.notes = {{0, Tap, 1, 0, 1},     {1, Tap, 1, 4, 1},
                 {2, Tap, 1, 2, 1},     {3, Chain, 4, 3, 1},
                 {4, Tap, 5.001f, 1, 1}, {5, Sub, 6, 0, 1}};
  chart.notesLeft = {{0, Tap, 1, 4},   {1, Hold, 2, 0}, {2, Chain, 3},
                     {3, Tap, 4},      {4, Tap, 5},     {5, Tap, 6},
                     {6, Hold, 1, 1},  {7, Tap, 2, 3}};
  chart.notesRight = {{0, Tap, 1, 1}, {1, Tap, 2, 3, .5f}, {2, Tap, 3},
                      {3, Chain, 4},  {4, Sub, 5},         {5, Tap, 2, 2, 2}};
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
}
void geometry() {
  dnx::Layout layout;
  layout.load(dnx::gameAssets / "data" / "layout.json");
  const auto &piano = layout.movement("PianoNoteNormal");
  near(piano.at(8, 8, .0390625).y, -400, .001,
       "Piano must reach the bottom line at note time");
  check(piano.at(8, 0, .0390625).y > 540,
        "Future notes must stay above the field");
  near(piano.at(8, 10, .0390625).y, -550, .001,
       "Expired notes must reach the exit");
  check(piano.at(8, 8.1, .0390625).y < -430,
        "Exit transition uses Perfect window in bars");
  const auto &pad = layout.movement("PadNormalNote");
  near(pad.at(8, 8, .0390625).x, 850, .001, "Pad must reach the side line");
  const auto &hold = layout.movement("PadHoldNote/FrontNote");
  const auto position = hold.at(8, 8, .0390625);
  near(dnx::projectNote(position, dnx::NoteSide::Right, true).x, 850, .001,
       "Right hold rotation");
  near(dnx::projectNote(position, dnx::NoteSide::Left, true).x, -850, .001,
       "Left hold reflection");
  const std::vector<dnx::Note> mixerNotes{
      {0, dnx::NoteType::Chain, 1.f, 4.f, 1.f, -1}};
  near(dnx::mixerSliderStep(0, mixerNotes, .5, 1.0 / 60), 0, .001,
       "Mixer must wait for its approach window");
  near(dnx::mixerSliderStep(0, mixerNotes, .8, 1.0 / 60), 96, .001,
       "Mixer must approach the note centre at dt*20");
  near(dnx::mixerSliderStep(123, mixerNotes, 2, 1.0 / 60), 123, .001,
       "Mixer must retain position after the last note");
  dnx::Chart chart;
  chart.barPerMin = 48.75f;
  chart.timeOffset = -.018f;
  near(dnx::chartBars(2, chart), 1.607, .00001, "Offset must be added in bars");
  near(dnx::audioSeconds(dnx::chartBars(2, chart), chart), 2, .00001,
       "Seek must invert the chart clock");
  const dnx::Score full{5000, 0, 0, 5000, 5000};
  check(full.value() == 1000000,
        "Dense charts must not overflow score arithmetic");
  const auto unicode = nlohmann::json::parse(R"({"name":"\uD834\uDD1E"})");
  check(unicode.at("name").get<std::string>() == "\xF0\x9D\x84\x9E",
        "JSON surrogate pair decoding");
}
void scrollSpeed() {
  dnx::Layout layout;
  layout.load(dnx::gameAssets / "data" / "layout.json");
  for (const auto prefab :
       {"PianoNoteNormal", "PadNormalNote", "PadHoldNote/FrontNote"}) {
    std::array<dnx::Point, 2> points;
    int index = 0;
    for (const float bpm : {90.f, 270.f}) {
      const float barsPerMinute = bpm / 4.f;
      auto movement = layout.movement(prefab);
      movement.enterSpeed = movement.exitSpeed =
          2 * dnx::normalizedDropSpeed(1.f, barsPerMinute);
      const double remainingBars = .3 * barsPerMinute / 60.0;
      points[index++] = movement.at(8, 8 - remainingBars, .0390625);
      near(60.0 / barsPerMinute / movement.enterSpeed, 2.0 / 3.0, .000001,
           "Travel time in seconds must be independent of BPM");
    }
    near(points[0].x, points[1].x, .001,
         "Equal seconds before hit must give equal horizontal position");
    near(points[0].y, points[1].y, .001,
         "Equal seconds before hit must give equal vertical position");
  }
  const float slow = dnx::normalizedDropSpeed(.8f, 48.25f);
  const float fast = dnx::normalizedDropSpeed(1.6f, 48.25f);
  near(fast / slow, 2, .000001,
       "The player's scroll speed must still control movement");
  const dnx::NoteMovement movement{{0, 100}, {0, 0}, {0, -100}, 1, 1, true};
  near(movement.at(1, 0, .04).y, 100, .0001, "Accel starts at the same edge");
  near(movement.at(1, .5, .04).y, 62.5, .0001,
       "Accel travels less than half the distance in the first half");
  near(movement.at(1, 1, .04).y, 0, .0001,
       "Accel reaches the line at the same judgment time");
  check(movement.at(1, -.5, .04).y > movement.at(1, 0, .04).y,
        "Accel extends the approach for an offscreen hold tail");
  std::println("90 / 270 BPM: Piano, Pad and Hold have equal positions and "
               "0.666667s travel at speed 1");
}

void audio() {
  check(SDL_Init(SDL_INIT_AUDIO), SDL_GetError());
  (void)dnx::resources().read(dnx::gameAssets / "data" / "layout.json");
  dnx::resources().mount(DNX_TEST_DIR, dnx::ResourceId("test"));
  {
    dnx::Audio audio;
    audio.init();
    for (int rate : {44100, 48000}) {
      audio.load(dnx::ResourceId("test") / (std::to_string(rate) + ".wav"));
      near(audio.duration(), 1, .001, "Duration must use source sample rate");
      audio.play();
      SDL_Delay(100);
      audio.play();
      check(audio.position() > .06, "Repeated play must preserve position");
      audio.pause();
      const double paused = audio.position();
      SDL_Delay(60);
      near(audio.position(), paused, .001, "Pause must freeze position");
      audio.play();
      SDL_Delay(80);
      check(audio.position() > paused + .03, "Resume must continue from pause");
      audio.pause();
      audio.seek(.5);
      audio.play();
      SDL_Delay(80);
      check(audio.position() > .53, "Paused seek must survive resume");
      audio.stop();
      audio.seek(.85);
      audio.play();
      SDL_Delay(240);
      check(!audio.isPlaying(), "Audio must stop at EOF");
      audio.stop();
      audio.seek(.4);
      audio.play();
      SDL_Delay(80);
      check(audio.position() > .43, "Stopped seek must survive start");
      audio.unload();
      check(!audio.isLoaded(),
            "Changing to a silent chart must unload previous audio");
    }
  }
  SDL_Quit();
}
void previewAudio() {
  check(SDL_Init(SDL_INIT_AUDIO), SDL_GetError());
  (void)dnx::resources().read(dnx::gameAssets / "data" / "layout.json");
  dnx::resources().mount(DNX_TEST_DIR, dnx::ResourceId("test"));
  {
    dnx::Audio audio;
    audio.init();
    audio.load(dnx::ResourceId("test") / "44100.wav");
    audio.seek(.88);
    audio.play(true);
    SDL_Delay(250);
    check(audio.isPlaying() && audio.isLooping(),
          "Preview keeps playing across the clip end");
    check(audio.position() < .5, "Preview wraps back to the beginning");
    audio.load(dnx::ResourceId("test") / "48000.wav");
    audio.play();
    check(!audio.isLooping(), "Loading gameplay audio clears preview looping");
    check(audio.position() < .2, "Gameplay audio starts at its beginning");
    audio.seek(.9);
    SDL_Delay(200);
    check(!audio.isPlaying(), "Gameplay audio stops at EOF instead of looping");
  }
  SDL_Quit();
  std::println("Preview loop and gameplay transition passed");
}

void timing() {
  auto library = dnx::loadLibrary(dnx::ResourceId("packages/index.json"));
  const auto sources = dnx::platform::discoverMusicPackages(
      dnx::platform::musicPackagesDirectory());
  const auto sample = std::ranges::find_if(sources, [](const auto &source) {
    return dnx::platform::musicPackageId(source) == "dynamix.event-bundle-002";
  });
  check(sample != sources.end(), "Timing sample music package exists");
  dnx::loadMusicPackages(library, std::span(&*sample, 1));
  dnx::Calibration calibration;
  calibration.load(dnx::gameAssets / "data" / "calibration.json");
  for (const auto &[name, expected] :
       std::array{std::pair{"Hemisphere", .6111666560173035},
                  std::pair{"Last farewell", .0507499985396862}}) {
    const auto song =
        std::ranges::find(library.songs, name, &dnx::SongEntry::name);
    check(song != library.songs.end(), "Timing sample song must exist");
    const auto ref =
        std::ranges::find(song->charts, "HARD", &dnx::ChartRef::difficulty);
    check(ref != song->charts.end(), "Timing sample HARD chart must exist");
    auto chart = dnx::loadChart(library.resolve(*song, ref->file));
    const double authored = chart.timeOffset;
    const double oldHit = dnx::audioSeconds(chart.notes.front().time, chart);
    chart.timeOffset =
        calibration.offsetFor(chart.songId, chart.mapId, chart.timeOffset);
    near(chart.timeOffset, expected, .0000001,
         "Chart must use the original calibration replacement");
    const double hit = dnx::audioSeconds(chart.notes.front().time, chart);
    near(dnx::chartBars(hit, chart), chart.notes.front().time, .000001,
         "Seeking and playback must share the calibrated clock");
    check(dnx::chartBars(.5, chart) < chart.notes.front().time,
          "The first note must not be judged before the music's matching beat");
    std::println(
        "{}: offset {:.6f} -> {:.6f} bars; first note {:.6f}s -> {:.6f}s", name,
        authored, chart.timeOffset, oldHit, hit);
  }
  near(calibration.offsetFor("_song_LastFarewell", "_map_setfree_H", 0),
       -1.6732500791549683, .0000001,
       "Map calibration must replace song calibration");
  near(calibration.offsetFor("local-song", "local-map", -.25f), -.25, .0000001,
       "Unlisted charts must keep their authored offset");
}

void corpus() {
  const auto library = dnx::loadLibrary(dnx::ResourceId("packages/index.json"));
  int count = 0;
  for (const std::size_t index : {0, 10, 100}) {
    if (index >= library.songs.size()) {
      throw std::runtime_error(
          std::format("Chart corpus sample index {} is unavailable in a "
                      "library of {} songs",
                      index, library.songs.size()));
    }
    const auto &song = library.songs[index];
    if (song.charts.empty()) {
      throw std::runtime_error(
          std::format("Chart corpus sample '{}' has no charts", song.name));
    }
    for (const auto &ref : std::span(song.charts).last(1)) {
      const auto chart = dnx::loadChart(library.resolve(song, ref.file));
      for (const auto *list :
           {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
        check(std::ranges::is_sorted(*list, {}, &dnx::Note::time),
              "Note lists must be chronological");
        for (const auto &note : *list) {
          if (note.type != dnx::NoteType::Hold) {
            continue;
          }
          const auto tail =
              std::ranges::find(*list, note.subId, &dnx::Note::id);
          check(tail != list->end(), "Hold tail id must resolve");
          check(tail->time >= note.time, "Hold tail must follow its head");
          check(tail->type == dnx::NoteType::Sub, "Hold tail must be SUB");
        }
      }
      ++count;
    }
  }
  std::println("Checked {} representative charts and their hold references",
               count);
}
} // namespace
int main(int argc, char **argv) try {
  if (argc == 2 && std::string_view(argv[1]) == "--chords") {
    chordHighlights();
    return 0;
  }
  if (argc == 2 && std::string_view(argv[1]) == "--preview") {
    previewAudio();
    return 0;
  }
  if (argc == 2 && std::string_view(argv[1]) == "--scroll") {
    scrollSpeed();
    return 0;
  }
  if (argc == 2 && std::string_view(argv[1]) == "--timing") {
    timing();
    return 0;
  }
  geometry();
  audio();
  corpus();
  std::println("Viewer regression checks passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "Regression failure: {}", error.what());
  return 1;
}
