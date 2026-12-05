#include "dnx/replay.h"
#include "dnx/app.h"
#include "dnx/gameplay_ending.h"
#include "dnx/pathutil.h"
#include "dnx/ui_widgets.h"
#include <chrono>
#include <cmath>
#include <fstream>
#include <imgui_internal.h>
#include <memory>
#include <print>
#include <sqlite3.h>
#include <stdexcept>
#include <tuple>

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

void verifyRankReplayLinks(const std::filesystem::path &database) {
  using namespace dnx;
  expect(initializeReplayDatabase(database), "create a fresh replay database");
  Replay first;
  first.data.chart = {"package/first", "first", "normal", std::string(64, 'a'),
                 "NORMAL"};
  first.summary.result = {700000, 70, 2, 3, Grade::C};
  first.data.frames.push_back({});
  auto second = first;
  second.data.chart = {"package/second", "second", "hard", std::string(64, 'b'),
                  "HARD"};
  second.summary.result = {940000, 90, 5, 1, Grade::S};
  constexpr auto rank = "package/rank";
  saveReplays(database, std::array{first, second}, rank);
  const auto firstRecords = listReplays(database, first.data.chart);
  expect(firstRecords.size() == 1, "rank stage is a regular song replay");
  const auto linkedId = firstRecords.front().id;

  auto betterSong = first;
  betterSong.summary.result.score = 950000;
  for (int attempt = 0; attempt < 6; ++attempt) {
    saveReplays(database, std::span(&betterSong, 1));
  }
  expect(listReplays(database, first.data.chart).size() == 5,
         "song replay list keeps its five-entry limit");

  auto lowerRank = second;
  lowerRank.summary.result.score = 600000;
  saveReplays(database, std::array{betterSong, lowerRank}, rank);
  const auto result = rankReplayScore(database, rank);
  expect(result && result->total.score == 1640000 && result->total.perfect == 160 &&
             result->total.good == 7 && result->total.miss == 4,
         "rank summary adds judgments from its linked song replays");
  expect(result->stages.size() == 2 &&
             result->stages.front().replayId == linkedId &&
             loadReplay(database, second.data.chart, result->stages.back().replayId),
         "per-song trimming and lower rank runs preserve ordered best-run links");

  saveReplays(database, std::array{betterSong, second}, rank);
  expect(!loadReplay(database, first.data.chart, linkedId),
         "unlinking an old rank lets the song replay limit prune its old record");

  auto invalid = second;
  invalid.summary.result.score = 1'000'001;
  bool rejected = false;
  try {
    saveReplays(database, std::array{betterSong, invalid}, rank);
  } catch (const std::exception &) {
    rejected = true;
  }
  expect(rejected && rankReplayScore(database, rank)->total.score == 1890000 &&
             listReplays(database, second.data.chart).size() == 3,
         "a failed batch rolls back all song and rank writes");

  sqlite3 *handle = nullptr;
  expect(sqlite3_open(pathToUtf8(database).c_str(), &handle) == SQLITE_OK,
         "open the test database");
  const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(handle, sqlite3_close);
  expect(sqlite3_exec(handle, "UPDATE replay_data SET input = X'FF'", nullptr,
                      nullptr, nullptr) == SQLITE_OK,
         "make inputs undecodable to check summary-only reads");
  const auto summaries = listReplays(database, first.data.chart);
  const auto rankSummary = rankReplayScore(database, rank);
  expect(summaries.size() == 5 && rankSummary &&
             rankSummary->total.score == 1890000,
         "song and rank summary queries do not parse input");
  rejected = false;
  try {
    loadReplay(database, first.data.chart, summaries.front().id);
  } catch (const std::exception &) {
    rejected = true;
  }
  expect(rejected, "input is decoded only when a replay is loaded for playback");
}
} // namespace

int main() try {
  using namespace dnx;
  TestDirectory directory;
  verifyRankReplayLinks(directory.path / "rank-test.sqlite3");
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
    "notes":[{"m_id":0,"m_type":0,"m_time":0.30,"m_position":4.5,"m_width":1,"m_subId":-1}],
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
  settings.gameOptions.preferBottomInOverlap = false;
  settings.gameOptions.judgeMode = JudgeMode::Fixed;
  settings.save(settingsPath);

  App app;
  expect(app.init(ResourceId("packages/index.json"), settingsPath,
                  directory.path / "music"),
         "app initializes");
  expect(app.loadSelectedChart() && app.state().chart.mapId == "replay-map",
         "select the replay fixture");
  expect(app.state().windows.perfect == .05859375f &&
             app.state().windows.good == .1875f &&
             app.state().windows.miss == .234375f,
         "the loaded 240 BPM chart uses the 160 BPM time windows");
  const auto &selectedSong = app.state().library.songs[app.state().currentSong];
  const auto &selectedChart = selectedSong.charts[app.state().currentChart];
  expect(app.state().replayChart.chartId == chartId &&
             app.state().replayChart.sha256.empty() &&
             app.replayChartFor(selectedSong, selectedChart).sha256.empty() &&
             app.replaysFor(app.state().replayChart).empty(),
         "starting a chart and looking up an empty replay list skip hashing");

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

  app.setStage(dnx::Stage::Gameplay);
  app.state().playing = true;
  app.state().nowBars = .24;
  const auto now = SDL_GetTicksNS();
  touch(app, SDL_EVENT_FINGER_DOWN, 2, .84f, .53f, now);
  app.runFor(0);
  expect(!app.judgments().track(NoteSide::Center)[0].result &&
             app.judgments().track(NoteSide::Right)[0].result == Judgment::Perfect,
         "the saved timing option gives the first overlap press to the Pad");
  app.state().nowBars = .29;
  const auto bottomTime = SDL_GetTicksNS();
  touch(app, SDL_EVENT_FINGER_DOWN, 1, .84f, .85f, bottomTime);
  touch(app, SDL_EVENT_FINGER_UP, 1, .84f, .85f, bottomTime);
  app.runFor(0);
  app.state().nowBars = .54;
  app.runFor(GameplayEnding::successDuration + .60);
  expect(app.stage() == dnx::Stage::Results && app.judgments().score().perfect == 3,
         "manual presses in both lanes and a held tail clear the chart");
  const auto chart = app.state().replayChart;
  expect(chart.sha256.size() == 64, "saving a manual clear computes the hash");
  const auto records = app.replaysFor(chart);
  expect(records.size() == 1 && records.front().result.grade == dnx::Grade::O &&
             records.front().result.perfect == 3 &&
             records.front().result.good == 0 &&
             records.front().result.miss == 0 &&
             records.front().judgeMode == JudgeMode::Fixed,
         "the best-score query includes grade, counts and the saved Judge mode");
  const auto database = directory.path / "replays.sqlite3";
  const auto recorded = loadReplay(database, chart, records.front().id);
  expect(recorded && records.front().result.score == 1'000'000 &&
             records.front().judgeMode == JudgeMode::Fixed &&
             records.front().playedAt > 0 &&
             recorded->frames.front().events.size() == 1 &&
             recorded->frames.front().active.size() == 1,
         "manual results persist the score, play time and touch state");

  app.setStage(dnx::Stage::SongSelect);
  app.state().settings.gameOptions.preferBottomInOverlap = true;
  app.state().settings.gameOptions.judgeMode = JudgeMode::Strict;
  app.state().settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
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
  const auto modeGlyphs = [](float left, float top, float right, float bottom) {
    const auto min = ui::position(left, top);
    const auto max = ui::position(right, bottom);
    std::vector<std::tuple<ImU32, float, float>> glyphs;
    for (const auto *list : ImGui::GetDrawData()->CmdLists) {
      for (const auto &vertex : list->VtxBuffer) {
        if (vertex.pos.x >= min.x && vertex.pos.y >= min.y &&
            vertex.pos.x < max.x && vertex.pos.y < max.y &&
            (vertex.col == IM_COL32(255, 220, 145, 255) ||
             vertex.col == ui::optionWarningAccent)) {
          glyphs.emplace_back(vertex.col, vertex.uv.x, vertex.uv.y);
        }
      }
    }
    return glyphs;
  };
  app.runFor(.9);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().replay, "the replay HUD is visible");
  app.state().playbackRate = 1.25;
  expect(app.state().gameRate() == 1.25,
         "replay playback uses the current rate setting");
  app.state().playbackRate = 1;
  const auto hudModes = modeGlyphs(900, 610, 1280, 720);
  expect(hudModes.size() == 48,
         "the HUD draws six gold Replay and six red Strict glyphs");
  app.runFor(GameplayEnding::successDuration + 2.55);
  expect(app.stage() == dnx::Stage::Results && app.state().replay &&
             app.state().effectiveAutoplayOptions().mode == AutoMode::Off &&
             std::abs(app.state().windows.perfectSec(60) - .040f) < 1e-5f &&
             app.judgments().track(NoteSide::Center)[0].result == Judgment::Good &&
             app.judgments().score().value() < records.front().result.score,
         "playback uses current judgment settings and the recorded touches");
  expect(hudModes == modeGlyphs(64, 610, 450, 690) &&
             modeGlyphs(900, 0, 1280, 100).empty(),
         "the results footer draws the same mode glyphs and colors as the HUD");
  const auto afterPlayback = app.replaysFor(chart);
  expect(afterPlayback.size() == 1 &&
             afterPlayback.front().result.score == records.front().result.score,
         "viewing a replay keeps the original score and does not save another record");

  app.setStage(dnx::Stage::SongSelect);
  auto incompatible = *recorded;
  incompatible.chartSignature ^= 1u;
  app.state().replay = std::move(incompatible);
  expect(!app.loadSelectedChart(), "playback checks the chart signature");
  app.state().replay.reset();
  auto wrongChart = *recorded;
  wrongChart.chart.sha256.assign(64, '0');
  app.state().replay = std::move(wrongChart);
  expect(!app.loadSelectedChart(), "playback checks the original chart bytes");
  app.state().replay.reset();

  expect(app.startReplay(ReplayId{-1}), "request an unavailable replay by ID");
  app.runFor(.65);
  expect(app.stage() == dnx::Stage::SongSelect && !app.state().replay &&
             app.state().replayError == TextId::ReplayChartUnavailable,
         "unavailable recordings return to selection during chart loading");

  app.state().settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
  expect(app.loadSelectedChart(), "reload the test chart");
  app.setStage(dnx::Stage::Gameplay);
  app.state().playing = true;
  app.state().nowBars = .54;
  app.runFor(GameplayEnding::successDuration + .7);
  expect(app.stage() == dnx::Stage::Results && app.judgments().score().perfect == 3 &&
             app.state().replayChart.sha256.empty() &&
             app.replaysFor(chart).size() == 1,
         "Auto clears skip hashing and recording");

  if (app.transitioning()) {
    app.runFor(SceneTransition::inDuration + .25);
  }
  const auto chartPath = pack / "songs/sample/maps/chart.json";
  const auto backupPath = chartPath.parent_path() / "chart-backup.json";
  std::filesystem::rename(chartPath, backupPath);
  app.retryResult();
  app.runFor(.65);
  std::filesystem::rename(backupPath, chartPath);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().chart.mapId == chartId &&
             app.state().replayChart.sha256.empty(),
         "retry uses the chart already in memory");

  app.setStage(dnx::Stage::SongSelect);
  app.state().settings.gameOptions.autoplay.mode = AutoMode::Off;
  app.state().settings.gameOptions.bleed = true;
  expect(app.loadSelectedChart(), "reload the failed-run fixture");
  app.state().chart.notes.resize(22, app.state().chart.notes.front());
  app.setStage(dnx::Stage::Gameplay);
  app.state().audio.load(gameAssets / "audio/result.ogg");
  app.state().audio.seek(.54);
  app.state().audio.play();
  app.state().playing = true;
  app.runFor(.3);
  expect(app.stage() == dnx::Stage::Gameplay && app.judgments().failed() &&
             app.state().audio.isPlaying() && app.state().audio.isFading(),
         "failure starts fading the song while the ending plays");
  app.runFor(1.8);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().audio.isPlaying(),
         "failure gives the song time to fade to silence before results");
  app.runFor(GameplayEnding::failedDuration + .7 - 2.1);
  expect(app.stage() == dnx::Stage::Results && app.judgments().failed() &&
             app.state().replayChart.sha256.empty() &&
             app.replaysFor(chart).size() == 1,
         "failed manual runs skip hashing and recording");

  Replay otherSong{*recorded, records.front()};
  otherSong.data.chart.songKey = "other.package/sample";
  for (int i : {3, 1, 6, 5, 2, 4, 7, 0}) {
    otherSong.summary.result.score = i;
    saveReplays(database, std::span(&otherSong, 1));
  }
  const auto ranked = app.replaysFor(otherSong.data.chart);
  expect(ranked.size() == 5 && ranked.front().result.score == 7 &&
             ranked.back().result.score == 3 &&
             app.replaysFor(chart).size() == 1,
         "each package-qualified chart retains its five highest scores");

  Replay otherDifficulty{*recorded, records.front()};
  otherDifficulty.data.chart.difficulty = "HARD";
  otherDifficulty.summary.result.score = 9;
  saveReplays(database, std::span(&otherDifficulty, 1));
  const auto hard = app.replaysFor(otherDifficulty.data.chart);
  expect(hard.size() == 1 && hard.front().result.score == 9 &&
             app.replaysFor(chart).front().result.score == 1'000'000,
         "the same song and map ID has independent lists by difficulty");

  Replay changedChart{*recorded, records.front()};
  std::ofstream(pack / "songs/sample/maps/chart.json", std::ios::app) << '\n';
  const auto &song = app.state().library.songs[app.state().currentSong];
  changedChart.data.chart = app.replayChartFor(song, song.charts[app.state().currentChart]);
  expect(app.replaysFor(changedChart.data.chart).empty() &&
             !loadReplay(database, changedChart.data.chart, records.front().id),
         "a hash mismatch is hidden from both summaries and direct playback");
  for (int i = 0; i < 7; ++i) {
    changedChart.summary.result.score = i;
    saveReplays(database, std::span(&changedChart, 1));
  }
  expect(app.replaysFor(changedChart.data.chart).size() == 5 &&
             app.replaysFor(changedChart.data.chart).front().result.score == 6 &&
             app.replaysFor(chart).size() == 1 &&
             loadReplay(database, chart, records.front().id).has_value(),
         "retention leaves the original revision's records intact");
  app.shutdown();
  std::println("Replay recording, playback, eligibility and retention passed");
  return 0;
} catch (const std::exception &error) {
  std::println(stderr, "replay: {}", error.what());
  return 1;
}
