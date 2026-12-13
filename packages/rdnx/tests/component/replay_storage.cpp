#include <memory>

#include <nlohmann/json.hpp>
#include <sqlite3.h>

#include <dnx/pathutil.h>
#include <dnx/replay.h>
#include <dnx/tests/fixtures.h>

namespace {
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

void verifyRetention(const std::filesystem::path &database) {
  using namespace dnx;
  initializeReplayDatabase(database);
  const ReplayChart chart{"package/sample", "sample", "map",
                          std::string(64, 'a'), "NORMAL"};
  Replay original;
  original.data.chart = chart;
  original.data.frames.push_back({});
  original.summary.result = {1'000'000, 1, 0, 0, Grade::O};
  saveReplays(database, std::span(&original, 1));
  const auto records = listReplays(database, chart);
  expect(records.size() == 1, "original revision saved");
  Replay otherSong = original;
  otherSong.data.chart.songKey = "other.package/sample";

  for (int i : {3, 1, 6, 5, 2, 4, 7, 0}) {
    otherSong.summary.result.score = i;
    saveReplays(database, std::span(&otherSong, 1));
  }

  const auto ranked = listReplays(database, otherSong.data.chart);
  expect(ranked.size() == 5 && ranked.front().result.score == 7 &&
             ranked.back().result.score == 3 &&
             listReplays(database, chart).size() == 1,
         "each package-qualified chart retains its five highest scores");

  Replay otherDifficulty = original;
  otherDifficulty.data.chart.difficulty = "HARD";
  otherDifficulty.summary.result.score = 9;
  saveReplays(database, std::span(&otherDifficulty, 1));
  const auto hard = listReplays(database, otherDifficulty.data.chart);
  expect(hard.size() == 1 && hard.front().result.score == 9 &&
             listReplays(database, chart).front().result.score == 1'000'000,
         "the same song and map ID has independent lists by difficulty");

  Replay changedChart = original;
  changedChart.data.chart.sha256.assign(64, 'b');

  for (int i = 0; i < 7; ++i) {
    changedChart.summary.result.score = i;
    saveReplays(database, std::span(&changedChart, 1));
  }

  expect(
      listReplays(database, changedChart.data.chart).size() == 5 &&
          listReplays(database, changedChart.data.chart).front().result.score ==
              6 &&
          listReplays(database, chart).size() == 1 &&
          loadReplay(database, chart, records.front().id).has_value(),
      "retention leaves the original revision's records intact");
}
} // namespace
int testMain() {
  test::TempDirectory directory;
  verifyRankReplayLinks(directory.path / "rank.sqlite3");
  verifyRetention(directory.path / "retention.sqlite3");
  return 0;
}
