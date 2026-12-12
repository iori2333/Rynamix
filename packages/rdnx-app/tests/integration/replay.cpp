#include "dnx/replay.h"
#include "app.h"
#include "dnx/app.h"
#include "dnx/gameplay_ending.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/ui_widgets.h"
#include "session_access.h"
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
using TestDirectory = test::TempDirectory;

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

void verifyRankReplayLinks(const std::filesystem::path &database) {
  using namespace dnx;
  expect(initializeReplayDatabase(database), "create a fresh replay database");
  Replay first;
  first.data.chart = {"package/first", "first", "normal", std::string(64, 'a'),
                      "NORMAL"};
  first.summary.result = {700000, 70, 2, 3, Grade::C};
  first.summary.playedAt = 1796500000000;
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
  expect(result && result->total.score == 1640000 &&
             result->total.grade == Grade::A &&
             result->playedAt == first.summary.playedAt &&
             result->total.perfect == 160 && result->total.good == 7 &&
             result->total.miss == 4,
         "rank summary adds judgments from its linked song replays");
  expect(
      result->stages.size() == 2 &&
          result->stages.front().score.grade == Grade::C &&
          result->stages.back().score.grade == Grade::S &&
          result->stages.front().replayId == linkedId &&
          loadReplay(database, second.data.chart,
                     result->stages.back().replayId),
      "per-song trimming and lower rank runs preserve ordered best-run links");

  saveReplays(database, std::array{betterSong, second}, rank);
  expect(
      !loadReplay(database, first.data.chart, linkedId),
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
  const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(handle,
                                                              sqlite3_close);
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
  expect(rejected,
         "input is decoded only when a replay is loaded for playback");

  using Json = nlohmann::json;
  const auto empty = Json::array();
  const auto invalidPayload = [&](const Json &payload) {
    const auto bytes = Json::to_cbor(payload);
    sqlite3_stmt *stmt = nullptr;
    expect(sqlite3_prepare_v2(handle, "UPDATE replay_data SET input = ?1", -1,
                              &stmt, nullptr) == SQLITE_OK,
           "prepare replay fixture");
    const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> update(
        stmt, sqlite3_finalize);
    expect(sqlite3_bind_blob64(stmt, 1, bytes.data(), bytes.size(),
                               SQLITE_STATIC) == SQLITE_OK &&
               sqlite3_step(stmt) == SQLITE_DONE,
           "write replay frame");
    try {
      loadReplay(database, first.data.chart, summaries.front().id);
    } catch (const std::runtime_error &) {
      return true;
    }
    return false;
  };
  const auto invalidFrame = [&](const Json &frame) {
    return invalidPayload(
        {{"canvas", {1920, 1080}}, {"frames", Json::array({frame})}});
  };
  const auto frames = Json::array({{0, 0, false, false, empty, empty}});
  expect(invalidPayload(frames) &&
             invalidPayload({{"canvas", {1280, 720}}, {"frames", frames}}),
         "playback rejects unmarked or mismatched coordinate systems");
  expect(invalidFrame({0, 0, false, false, empty, empty, 0}) &&
             invalidFrame({0, 0, false, false, nullptr, empty}) &&
             invalidFrame({0, 0, false, false, empty, Json::object()}) &&
             invalidFrame(
                 {0, 0, false, false, {{true, 1, 2, 0, 0, 0, 1, 0}}, empty}) &&
             invalidFrame({0, 0, false, false, empty, {{true, 1, 2, 0, 0, 0}}}),
         "replay frames, events and pointers must match the writer's layout");
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  TestDirectory directory;
  verifyRankReplayLinks(directory.path / "rank-test.sqlite3");
  const auto pack = directory.path / "music" / "replay.test";
  write(pack / "package.json", R"({
    "id":"replay.test", "name":"Replay test", "author":"Test",
    "version":"1.0", "songs":["sample"], "ranks":["test-rank"]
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

  const auto rankRoot = pack / "ranks/test-rank";
  nlohmann::json rewards = nlohmann::json::array();
  for (int i = 0; i < 4; ++i) {
    const auto id = "reward-" + std::to_string(i + 1);
    write(rankRoot / "decorations/titles" / id / "decoration.json",
          nlohmann::json{{"id", id}, {"name", id}}.dump());
    rewards.push_back(
        {{"grade", i == 0 ? nlohmann::json(nullptr)
                          : nlohmann::json(std::string(1, "BASX"[i]))},
         {"decorations", {{"titles", {id}}}}});
  }
  write(rankRoot / "rank.json", nlohmann::json{{"schemaVersion", 1},
                                               {"id", "test-rank"},
                                               {"name", "Test rank"},
                                               {"cover", ""},
                                               {"preview", ""},
                                               {"stages",
                                                {{{"packageId", "replay.test"},
                                                  {"songId", "sample"},
                                                  {"chartId", "replay-map"}}}},
                                               {"rewards", rewards}}
                                    .dump());
  const auto progress = directory.path / "replays.sqlite3";
  initializeReplayDatabase(progress);
  Replay historical;
  historical.data.chart = {"replay.test/sample", "sample", "replay-map",
                           std::string(64, 'a'), "NORMAL"};
  historical.data.frames.push_back({});
  historical.summary.result = {960000, 100, 1, 0, Grade::X};
  saveReplays(progress, std::span(&historical, 1), "replay.test/test-rank");

  constexpr std::string_view songKey = "replay.test/sample";
  const auto settingsPath = directory.path / "settings.json";
  ViewerSettings settings;
  settings.librarySelection.songKey = songKey;
  settings.librarySelection.chartId = "replay-map";
  settings.gameOptions.autoplay.mode = AutoMode::Off;
  settings.gameOptions.judgeMode = JudgeMode::Fixed;
  settings.save(settingsPath);

  App app;
  expect(test::initApp(app, settingsPath), "app initializes");
  expect(app.state().settings.unlockedDecorations.size() == 4 &&
             ViewerSettings::load(settingsPath).unlockedDecorations.size() == 4,
         "startup awards and persists every tier earned by historical rank "
         "clears");
  const auto &titles =
      app.state().library.decorations[slotIndex(DecorationSlot::Title)];
  for (int i = 1; i <= 4; ++i) {
    const auto path = "replay.test/ranks/test-rank/decorations/titles/reward-" +
                      std::to_string(i) + "/decoration.json";
    expect(selectedDecoration(titles, path) != nullptr,
           "earned rank titles reuse the ordinary decoration catalog");
  }

  expect(app.loadSelectedChart() &&
             app.state().session.chart().mapId == "replay-map",
         "select the replay fixture");
  app.setStage(dnx::Stage::Gameplay);
  app.state().session.setPlaying(true);
  SessionTestAccess::setBars(app.state().session, .24);
  const auto now = SDL_GetTicksNS();
  touch(app, SDL_EVENT_FINGER_DOWN, 2, .84f, .53f, now);
  app.runFor(0);
  expect(!app.judgments().track(NoteSide::Center)[0].result &&
             app.judgments().track(NoteSide::Right)[0].result ==
                 Judgment::Perfect,
         "the closer Pad receives the first overlap press");
  SessionTestAccess::setBars(app.state().session, .345);
  const auto bottomTime = SDL_GetTicksNS();
  touch(app, SDL_EVENT_FINGER_DOWN, 1, .84f, .85f, bottomTime);
  touch(app, SDL_EVENT_FINGER_UP, 1, .84f, .85f, bottomTime);
  app.runFor(0);
  SessionTestAccess::setBars(app.state().session, .56);
  app.runFor(0);
  expect(app.judgments().score().perfect == 3 && !app.state().session.playing(),
         "manual input settles both lanes and the held tail");
  // Persistence owns the settled result, not the banner's display duration.
  // Playback below still exercises natural completion through the real loop.
  app.setStage(Stage::Results);
  const auto chart = app.state().replayChart;
  expect(chart.sha256.size() == 64, "saving a manual clear computes the hash");
  const auto records = app.replaysFor(chart);
  expect(
      records.size() == 1 && records.front().result.grade == dnx::Grade::O &&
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
             recorded->frames.front().active.size() == 1 &&
             std::abs(recorded->frames.front().events.front().x -
                      .84f * canvas::width) < 1 &&
             std::abs(recorded->frames.front().active.front().y -
                      .53f * canvas::height) < 1,
         "manual results persist the score, play time and touch state");

  app.setStage(dnx::Stage::SongSelect);
  app.state().settings.gameOptions.judgeMode = JudgeMode::Strict;
  app.state().settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
  // Replay on a different output size. Recorded positions must stay in canvas
  // units.
  expect(SDL_SetWindowSize(SDL_GetRenderWindow(app.state().render.handle()),
                           640, 360),
         "resize playback window");
  expect(app.startReplay(records.front().id),
         "saved recording starts playback");
  // Each runFor resets its frame clock. Pump longer slices so the software
  // renderer can advance the ending even when one frame takes over 100 ms.
  test::waitUntil(
      [&] { return app.stage() == Stage::Results && app.state().replay; },
      std::chrono::seconds(8), [&] { app.runFor(1); },
      "recorded input plays through to results");
  expect(app.stage() == dnx::Stage::Results && app.state().replay &&
             app.state().effectiveAutoplayOptions().mode == AutoMode::Off &&
             std::abs(app.state().session.windows().perfectSec(60) - .040f) <
                 1e-5f &&
             app.judgments().track(NoteSide::Center)[0].result ==
                 Judgment::Good &&
             app.judgments().score().value() < records.front().result.score,
         "playback uses current judgment settings and the recorded touches");
  const auto afterPlayback = app.replaysFor(chart);
  expect(afterPlayback.size() == 1 &&
             afterPlayback.front().result.score == records.front().result.score,
         "viewing a replay keeps the original score and does not save another "
         "record");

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

  app.setStage(dnx::Stage::SongSelect);
  app.state().settings.gameOptions.autoplay.mode = AutoMode::Off;
  app.state().settings.gameOptions.bleed = true;
  expect(app.loadSelectedChart(), "reload the failed-run fixture");
  SessionTestAccess::chart(app.state().session)
      .notes.resize(
          22, SessionTestAccess::chart(app.state().session).notes.front());
  app.setStage(dnx::Stage::Gameplay);
  app.state().audio.load(test::cue);
  app.state().audio.seek(.54);
  app.state().audio.play();
  app.state().session.setPlaying(true);
  app.runFor(.3);
  expect(app.stage() == dnx::Stage::Gameplay && app.judgments().failed() &&
             app.state().audio.isPlaying() && app.state().audio.isFading(),
         "failure starts fading the song while the ending plays");
  // The failure is already settled. Exercise result persistence directly;
  // waiting for its visual banner adds no recording or database coverage.
  app.setStage(Stage::Results);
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
  changedChart.data.chart =
      app.replayChartFor(song, song.charts[app.state().currentChart]);
  expect(app.replaysFor(changedChart.data.chart).empty() &&
             !loadReplay(database, changedChart.data.chart, records.front().id),
         "a hash mismatch is hidden from both summaries and direct playback");
  for (int i = 0; i < 7; ++i) {
    changedChart.summary.result.score = i;
    saveReplays(database, std::span(&changedChart, 1));
  }
  expect(app.replaysFor(changedChart.data.chart).size() == 5 &&
             app.replaysFor(changedChart.data.chart).front().result.score ==
                 6 &&
             app.replaysFor(chart).size() == 1 &&
             loadReplay(database, chart, records.front().id).has_value(),
         "retention leaves the original revision's records intact");
  app.shutdown();
  std::println("Replay recording, playback, eligibility and retention passed");
  return 0;
}
