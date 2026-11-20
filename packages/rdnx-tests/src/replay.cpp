#include "dnx/replay.h"
#include "dnx/app.h"
#include "dnx/gameplay_ending.h"
#include <chrono>
#include <fstream>
#include <imgui_internal.h>
#include <print>
#include <stdexcept>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

struct TestDirectory {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      std::format("rdnx-replay-{}",
                  std::chrono::steady_clock::now().time_since_epoch().count());
  TestDirectory() {
    expect(std::filesystem::create_directory(path), "create test directory");
  }
  ~TestDirectory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

void write(const std::filesystem::path &path, std::string_view contents) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream output(path);
  output << contents;
  expect(output.good(), "write replay fixture");
}

void touch(dnx::App &app, SDL_EventType type, SDL_FingerID id, float x, float y,
           Uint64 timestamp) {
  SDL_Event e{};
  e.type = type;
  e.tfinger.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  e.tfinger.touchID = 1;
  e.tfinger.fingerID = id;
  e.tfinger.x = x;
  e.tfinger.y = y;
  e.tfinger.timestamp = timestamp;
  expect(SDL_PushEvent(&e), "queue a touch");
}

void click(dnx::App &app, float x, float y) {
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  int width, height;
  SDL_GetWindowSize(window, &width, &height);
  const auto now = SDL_GetTicksNS();
  touch(app, SDL_EVENT_FINGER_DOWN, 3, x / width, y / height, now);
  touch(app, SDL_EVENT_FINGER_UP, 3, x / width, y / height, now);
  app.runFor(.12);
}
} // namespace

int main() try {
  using namespace dnx;
  TestDirectory directory;
  const auto pack = directory.path / "music" / "replay.test";
  write(pack / "package.json", R"({
    "id":"replay.test", "name":"Replay test", "author":"Test",
    "version":"1.0", "songs":["sample"]
  })");
  write(pack / "songs/sample/song.json", R"({
    "id":"sample", "name":"Replay Test", "author":"Test", "genre":"Test",
    "bpm":240, "duration":1, "defaultOrder":1000,
    "cover":"", "preview":"", "audio":"",
    "charts":[{"file":"maps/chart.json", "id":"replay-map","difficulty":"NORMAL","level":1}]
  })");
  write(pack / "songs/sample/maps/chart.json", R"({
    "song":"Replay Test", "songId":"sample", "mapId":"replay-map","difficulty":"NORMAL",
    "level":1, "barPerMin":60, "timeOffset":0, "leftRegion":0, "rightRegion":2,
    "notes":[{"m_id":0,"m_type":0,"m_time":0.25,"m_position":2,"m_width":1,"m_subId":-1}],
    "notesLeft":[],
    "notesRight":[
      {"m_id":1,"m_type":2,"m_time":0.25,"m_position":2,"m_width":1,"m_subId":2},
      {"m_id":2,"m_type":3,"m_time":0.55,"m_position":2,"m_width":1,"m_subId":-1}]
  })");

  constexpr std::string_view songKey = "replay.test/sample";
  constexpr std::string_view chartId = "replay-map";
  const auto settingsPath = directory.path / "settings.json";
  ViewerSettings settings;
  settings.librarySelection.songKey = songKey;
  settings.librarySelection.chartId = "replay-map";
  settings.gameOptions.autoplay.mode = AutoMode::Off;
  settings.save(settingsPath);

  App app;
  expect(app.init(ResourceId("packages/index.json"), settingsPath,
                  directory.path / "music"),
         "app initializes");
  expect(app.loadSelectedChart() && app.state().chart.mapId == "replay-map",
         "select the replay fixture");
  expect(app.state().replayChart.chartId == chartId &&
             app.state().replayChart.sha256.size() == 64 &&
             app.replaysFor(app.state().replayChart).empty(),
         "a new chart has a SHA-256 identity and no replay score");

  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  auto &popups = ImGui::GetCurrentContext()->OpenPopupStack;
  expect(SDL_SetWindowSize(window, 1200, 675), "use a fractional UI scale");
  app.runFor(.1);
  click(app, 872, 600);
  expect(!popups.empty() && popups.back().Window,
         "the Replay icon opens the empty picker");
  expect(!popups.back().Window->ScrollbarY,
         "the empty Replay picker fits without a scrollbar at fractional scale");
  click(app, 1100, 110);
  expect(SDL_SetWindowSize(window, 1280, 720), "restore the window size");

  app.setStage(1);
  app.state().playing = true;
  app.state().nowBars = .24;
  const auto now = SDL_GetTicksNS();
  touch(app, SDL_EVENT_FINGER_DOWN, 1, .5f, .85f, now);
  touch(app, SDL_EVENT_FINGER_DOWN, 2, .9f, .5f, now);
  touch(app, SDL_EVENT_FINGER_UP, 1, .5f, .85f, now);
  app.runFor(0);
  app.state().nowBars = .54;
  app.runFor(GameplayEnding::successDuration + .60);
  expect(app.stage() == 3 && app.judgments().score().perfect == 3,
         "a manual chord and held tail clear the chart");
  const auto chart = app.state().replayChart;
  const auto records = app.replaysFor(chart);
  expect(records.size() == 1 && records.front().result.grade == 'O' &&
             records.front().result.perfect == 3 &&
             records.front().result.good == 0 &&
             records.front().result.miss == 0,
         "the best-score query includes grade and judgment counts");
  const auto recorded = app.replayFor(chart, records.front().id);
  expect(recorded && recorded->summary.result.score == 1'000'000 &&
             recorded->summary.playedAt > 0 &&
             recorded->frames.front().events.size() == 3 &&
             recorded->frames.front().active.size() == 1,
         "manual results persist the score, play time and touch state");

  app.setStage(0);
  app.runFor(.1);
  click(app, 570, 640);
  expect(!popups.empty() && popups.back().Window,
         "touching the bottom-left best score opens the judgment counts");
  click(app, 1200, 120);
  click(app, 930, 640);
  expect(!popups.empty() && popups.back().Window,
         "the Replay icon opens the song's recording list");
  auto *popup = popups.back().Window;
  click(app, popup->InnerRect.GetCenter().x, popup->InnerRect.Min.y + 100);
  app.runFor(GameplayEnding::successDuration + 1.55);
  expect(
      app.stage() == 3 && app.state().replay &&
          app.judgments().score().value() == recorded->summary.result.score &&
          app.judgments().score().perfect == 3,
      "playing the recording through the picker reproduces the manual score");
  expect(app.replaysFor(chart).size() == 1,
         "viewing a replay does not save another record");

  app.setStage(0);
  auto incompatible = *recorded;
  incompatible.chartSignature ^= 1u;
  expect(app.startReplay(std::move(incompatible)),
         "open an incompatible recording");
  app.runFor(.65);
  expect(app.stage() == 0 && !app.state().replay &&
             !app.state().replayError.empty(),
         "outdated recordings return to the library without starting gameplay");

  app.state().settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
  expect(app.loadSelectedChart(), "reload the test chart");
  app.setStage(1);
  app.state().playing = true;
  app.state().nowBars = .54;
  app.runFor(GameplayEnding::successDuration + .7);
  expect(app.stage() == 3 && app.judgments().score().perfect == 3 &&
             app.replaysFor(chart).size() == 1,
         "Auto clears do not save a record");

  app.setStage(0);
  app.state().settings.gameOptions.autoplay.mode = AutoMode::Off;
  app.state().settings.gameOptions.bleed = true;
  expect(app.loadSelectedChart(), "reload the failed-run fixture");
  app.state().chart.notes.resize(12, app.state().chart.notes.front());
  app.setStage(1);
  app.state().playing = true;
  app.state().nowBars = .54;
  app.runFor(GameplayEnding::failedDuration + .7);
  expect(app.stage() == 3 && app.judgments().failed() &&
             app.replaysFor(chart).size() == 1,
         "failed manual runs do not save a record");

  const auto database = directory.path / "replays.sqlite3";
  auto otherSong = *recorded;
  otherSong.chart.songKey = "other.package/sample";
  for (int i : {3, 1, 6, 5, 2, 4, 7, 0}) {
    otherSong.summary.result.score = i;
    saveReplay(database, otherSong);
  }
  const auto ranked = app.replaysFor(otherSong.chart);
  expect(ranked.size() == 5 && ranked.front().result.score == 7 &&
             ranked.back().result.score == 3 &&
             app.replaysFor(chart).size() == 1,
         "each package-qualified chart retains its five highest scores");

  auto otherDifficulty = *recorded;
  otherDifficulty.chart.difficulty = "HARD";
  otherDifficulty.summary.result.score = 9;
  saveReplay(database, otherDifficulty);
  const auto hard = app.replaysFor(otherDifficulty.chart);
  expect(hard.size() == 1 && hard.front().result.score == 9 &&
             app.replaysFor(chart).front().result.score == 1'000'000,
         "the same song and map ID has independent lists by difficulty");

  auto changedChart = *recorded;
  std::ofstream(pack / "songs/sample/maps/chart.json", std::ios::app) << '\n';
  const auto &song = app.state().library.songs[app.state().currentSong];
  changedChart.chart = app.replayChartFor(song, song.charts[app.state().currentChart]);
  expect(app.replaysFor(changedChart.chart).empty() &&
             !app.replayFor(changedChart.chart, records.front().id),
         "a hash mismatch is hidden from both summaries and direct playback");
  for (int i = 0; i < 7; ++i) {
    changedChart.summary.result.score = i;
    saveReplay(database, changedChart);
  }
  expect(app.replaysFor(changedChart.chart).size() == 5 &&
             app.replaysFor(changedChart.chart).front().result.score == 6 &&
             app.replaysFor(chart).size() == 1 &&
             app.replayFor(chart, records.front().id).has_value(),
         "retention leaves the original revision's records intact");
  app.shutdown();
  std::println("Replay recording, playback, eligibility and retention passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "replay: {}", error.what());
  return 1;
}
