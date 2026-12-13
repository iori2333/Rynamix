#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>
#include <picosha2.h>
#include <sqlite3.h>

#include <dnx/game/canvas.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/replay.h>

namespace dnx {
namespace {
using nlohmann::json;
using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

void require(sqlite3 *db, int status, int expected = SQLITE_OK) {
  if (status != expected) {
    throw std::runtime_error(sqlite3_errmsg(db));
  }
}

void exec(sqlite3 *db, const char *sql) {
  require(db, sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
}

Statement prepare(sqlite3 *db, const char *sql) {
  sqlite3_stmt *stmt = nullptr;
  require(db, sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr));
  return Statement(stmt, sqlite3_finalize);
}

void bindText(sqlite3_stmt *stmt, int index, const std::string &value) {
  require(sqlite3_db_handle(stmt),
          sqlite3_bind_text64(stmt, index, value.data(), value.size(),
                              SQLITE_TRANSIENT, SQLITE_UTF8));
}

void bindChart(sqlite3_stmt *stmt, const ReplayChart &chart) {
  bindText(stmt, 1, chart.songKey);
  bindText(stmt, 2, chart.chartId);
  bindText(stmt, 3, chart.sha256);
  bindText(stmt, 4, chart.difficulty);
}

Database openDatabase(const std::filesystem::path &path, bool write) {
  if (!write && !std::filesystem::exists(path)) {
    return Database(nullptr, sqlite3_close);
  }

  if (write && !path.parent_path().empty()) {
    std::filesystem::create_directories(path.parent_path());
  }

  sqlite3 *db = nullptr;
  const int status = sqlite3_open_v2(
      pathToUtf8(path).c_str(), &db,
      write ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY,
      nullptr);
  Database connection(db, sqlite3_close);

  if (!connection) {
    throw std::runtime_error(sqlite3_errstr(status));
  }

  require(db, status);
  require(db, sqlite3_busy_timeout(db, 3000));

  if (write) {
    exec(db, "PRAGMA foreign_keys = ON");
    exec(db, "BEGIN IMMEDIATE");
  }

  // The caller commits writes after both ranking metadata and input are
  // updated.
  return connection;
}

ReplayScore readScore(sqlite3_stmt *row, int offset) {
  const auto *grade = sqlite3_column_text(row, offset + 1);
  if (!grade || !grade[0]) {
    throw std::runtime_error("Invalid replay grade");
  }
  return {sqlite3_column_int(row, offset), sqlite3_column_int(row, offset + 2),
          sqlite3_column_int(row, offset + 3),
          sqlite3_column_int(row, offset + 4), static_cast<Grade>(grade[0])};
}

ReplaySummary readSummary(sqlite3_stmt *row) {
  return {ReplayId{sqlite3_column_int64(row, 0)}, sqlite3_column_int64(row, 1),
          readScore(row, 2),
          static_cast<JudgeMode>(sqlite3_column_int(row, 7))};
}

json writePayload(const ReplayData &replay) {
  auto frames = json::array();

  for (const auto &frame : replay.frames) {
    auto events = json::array();

    for (const auto &e : frame.events) {
      events.push_back({e.id.source == PointerFrame::Source::Touch,
                        std::to_underlying(e.id.device),
                        std::to_underlying(e.id.finger),
                        static_cast<int>(e.phase), e.x, e.y, e.timestamp});
    }

    auto active = json::array();

    for (const auto &p : frame.active) {
      active.push_back({p.id.source == PointerFrame::Source::Touch,
                        std::to_underlying(p.id.device),
                        std::to_underlying(p.id.finger), p.x, p.y});
    }

    frames.push_back({frame.bars, frame.dt, frame.interactive, frame.playing,
                      std::move(events), std::move(active)});
  }

  return {{"canvas", {canvas::width, canvas::height}},
          {"frames", std::move(frames)}};
}

PointerFrame::Id readPointerId(const json &data) {
  return {data.at(0).get<bool>() ? PointerFrame::Source::Touch
                                 : PointerFrame::Source::Mouse,
          data.at(1).get<PointerFrame::DeviceId>(),
          data.at(2).get<PointerFrame::FingerId>()};
}

void readPayload(ReplayData &result, const json &payload) {
  if (!payload.is_object() || !payload.contains("canvas") ||
      payload.at("canvas") != json::array({canvas::width, canvas::height})) {
    throw std::runtime_error("Invalid replay canvas");
  }

  const auto &frames = payload.at("frames");

  if (!frames.is_array() || frames.empty() || frames.size() > maxReplayFrames) {
    throw std::runtime_error("Invalid replay data");
  }

  result.frames.reserve(frames.size());

  for (const auto &value : frames) {
    if (!value.is_array() || value.size() != 6 || !value.at(4).is_array() ||
        !value.at(5).is_array()) {
      throw std::runtime_error("Invalid replay frame");
    }

    ReplayFrame frame;
    value.at(0).get_to(frame.bars);
    value.at(1).get_to(frame.dt);
    value.at(2).get_to(frame.interactive);
    value.at(3).get_to(frame.playing);

    if (!std::isfinite(frame.bars) || !std::isfinite(frame.dt) ||
        frame.dt < 0) {
      throw std::runtime_error("Invalid replay clock");
    }

    for (const auto &e : value.at(4)) {
      if (!e.is_array() || e.size() != 7) {
        throw std::runtime_error("Invalid replay event fields");
      }
      const auto phase = e.at(3).get<int>();
      const auto x = e.at(4).get<float>(), y = e.at(5).get<float>();
      if (phase < 0 || phase > static_cast<int>(PointerFrame::Phase::Cancel) ||
          !std::isfinite(x) || !std::isfinite(y)) {
        throw std::runtime_error("Invalid replay input event");
      }
      frame.events.push_back({readPointerId(e),
                              static_cast<PointerFrame::Phase>(phase), x, y,
                              e.at(6).get<std::uint64_t>()});
    }

    for (const auto &p : value.at(5)) {
      if (!p.is_array() || p.size() != 5) {
        throw std::runtime_error("Invalid replay pointer fields");
      }
      const auto x = p.at(3).get<float>(), y = p.at(4).get<float>();
      if (!std::isfinite(x) || !std::isfinite(y)) {
        throw std::runtime_error("Invalid replay pointer position");
      }
      frame.active.push_back({readPointerId(p), x, y});
    }

    result.frames.push_back(std::move(frame));
  }
}

} // namespace

std::uint32_t replayChartSignature(const Chart &chart) {
  json data = {chart.barPerMin, chart.timeOffset, chart.leftRegion,
               chart.rightRegion};
  for (const auto *lane : {&chart.notes, &chart.notesLeft, &chart.notesRight}) {
    auto notes = json::array();
    for (const auto &n : *lane) {
      notes.push_back({std::to_underlying(n.id), n.type, n.time, n.position,
                       n.width, std::to_underlying(n.subId)});
    }
    data.push_back(std::move(notes));
  }
  const auto bytes = json::to_cbor(data);
  return platform::crc32(bytes);
}

std::string replayChartHash(std::span<const std::uint8_t> chartBytes) {
  return picosha2::hash256_hex_string(chartBytes.begin(), chartBytes.end());
}

bool initializeReplayDatabase(const std::filesystem::path &database) {
  const bool created = !std::filesystem::exists(database);
  const auto db = openDatabase(database, true);

  exec(db.get(), R"sql(
      CREATE TABLE IF NOT EXISTS replay_data (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        song_key TEXT NOT NULL,
        song_id TEXT NOT NULL,
        chart_id TEXT NOT NULL,
        chart_sha256 TEXT NOT NULL CHECK(length(chart_sha256) = 64),
        difficulty TEXT NOT NULL,
        chart_signature INTEGER NOT NULL,
        input BLOB NOT NULL
      );
      CREATE INDEX IF NOT EXISTS replay_data_chart ON replay_data
        (song_key, chart_id, chart_sha256, difficulty);
      CREATE TABLE IF NOT EXISTS song_replay (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        replay_data_id INTEGER NOT NULL REFERENCES replay_data(id),
        played_at_ms INTEGER NOT NULL CHECK(played_at_ms BETWEEN 0 AND 9223372036854),
        score INTEGER NOT NULL CHECK(score BETWEEN 0 AND 1000000),
        grade TEXT NOT NULL CHECK(length(grade) = 1),
        perfect INTEGER NOT NULL CHECK(perfect >= 0),
        good INTEGER NOT NULL CHECK(good >= 0),
        miss INTEGER NOT NULL CHECK(miss >= 0),
        judge_mode INTEGER NOT NULL CHECK(judge_mode BETWEEN 0 AND 2)
      );
      CREATE INDEX IF NOT EXISTS song_replay_data ON song_replay(replay_data_id);
      CREATE TABLE IF NOT EXISTS rank_replay (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        rank_key TEXT NOT NULL UNIQUE,
        played_at_ms INTEGER NOT NULL,
        score INTEGER NOT NULL CHECK(score >= 0),
        grade TEXT NOT NULL CHECK(length(grade) = 1),
        perfect INTEGER NOT NULL CHECK(perfect >= 0),
        good INTEGER NOT NULL CHECK(good >= 0),
        miss INTEGER NOT NULL CHECK(miss >= 0),
        song_replay_ids TEXT NOT NULL CHECK(
          json_valid(song_replay_ids) AND json_type(song_replay_ids) = 'array'
          AND json_array_length(song_replay_ids) > 0)
      );
    )sql");
  exec(db.get(), "COMMIT");

  return created;
}

bool hasReplayCandidates(const std::filesystem::path &database,
                         const ReplayChart &chart) {
  const auto db = openDatabase(database, false);
  if (!db) {
    return false;
  }
  const auto query = prepare(db.get(), R"sql(
    SELECT 1 FROM replay_data
     WHERE song_key = ?1 AND chart_id = ?2 AND difficulty = ?3
     LIMIT 1
  )sql");
  bindText(query.get(), 1, chart.songKey);
  bindText(query.get(), 2, chart.chartId);
  bindText(query.get(), 3, chart.difficulty);
  const int status = sqlite3_step(query.get());
  if (status == SQLITE_ROW) {
    return true;
  }
  require(db.get(), status, SQLITE_DONE);
  return false;
}

std::vector<ReplaySummary> listReplays(const std::filesystem::path &database,
                                       const ReplayChart &chart) {
  const auto db = openDatabase(database, false);
  if (!db) {
    return {};
  }
  const auto query = prepare(db.get(), R"sql(
    SELECT s.id, s.played_at_ms, s.score, s.grade, s.perfect, s.good, s.miss,
           s.judge_mode
      FROM replay_data d JOIN song_replay s ON s.replay_data_id = d.id
     WHERE d.song_key = ?1 AND d.chart_id = ?2 AND d.chart_sha256 = ?3
       AND d.difficulty = ?4
     ORDER BY s.score DESC, s.played_at_ms DESC, s.id DESC LIMIT 5
  )sql");
  bindChart(query.get(), chart);
  std::vector<ReplaySummary> result;
  int status;
  while ((status = sqlite3_step(query.get())) == SQLITE_ROW) {
    result.push_back(readSummary(query.get()));
  }
  require(db.get(), status, SQLITE_DONE);
  return result;
}

namespace {
void bindScore(sqlite3_stmt *stmt, int offset, const ReplayScore &score) {
  auto *db = sqlite3_db_handle(stmt);
  require(db, sqlite3_bind_int(stmt, offset, score.score));
  bindText(stmt, offset + 1, std::string(1, std::to_underlying(score.grade)));
  require(db, sqlite3_bind_int(stmt, offset + 2, score.perfect));
  require(db, sqlite3_bind_int(stmt, offset + 3, score.good));
  require(db, sqlite3_bind_int(stmt, offset + 4, score.miss));
}

void trimReplays(sqlite3 *db, std::span<const ReplayChart> charts) {
  const auto songs = prepare(db, R"sql(
    DELETE FROM song_replay WHERE id IN (
      SELECT s.id FROM replay_data d
      JOIN song_replay s ON s.replay_data_id = d.id
      WHERE d.song_key = ?1 AND d.chart_id = ?2 AND d.chart_sha256 = ?3
        AND d.difficulty = ?4
      ORDER BY s.score DESC, s.played_at_ms DESC, s.id DESC LIMIT -1 OFFSET 5
    ) AND id NOT IN (
      SELECT stage.value FROM rank_replay r, json_each(r.song_replay_ids) stage
    )
  )sql");
  const auto data = prepare(db, R"sql(
    DELETE FROM replay_data
     WHERE song_key = ?1 AND chart_id = ?2 AND chart_sha256 = ?3 AND difficulty = ?4
       AND NOT EXISTS (
         SELECT 1 FROM song_replay s WHERE s.replay_data_id = replay_data.id
       )
  )sql");

  for (const auto &chart : charts) {
    bindChart(songs.get(), chart);
    require(db, sqlite3_step(songs.get()), SQLITE_DONE);
    require(db, sqlite3_reset(songs.get()));
    bindChart(data.get(), chart);
    require(db, sqlite3_step(data.get()), SQLITE_DONE);
    require(db, sqlite3_reset(data.get()));
  }
}
} // namespace

std::optional<ReplayData> loadReplay(const std::filesystem::path &database,
                                     const ReplayChart &chart, ReplayId id) {
  const auto db = openDatabase(database, false);

  if (!db) {
    return std::nullopt;
  }

  const auto query = prepare(db.get(), R"sql(
    SELECT d.chart_signature, d.input
      FROM replay_data d JOIN song_replay s ON s.replay_data_id = d.id
     WHERE d.song_key = ?1 AND d.chart_id = ?2 AND d.chart_sha256 = ?3
       AND d.difficulty = ?4 AND s.id = ?5
  )sql");
  bindChart(query.get(), chart);
  require(db.get(), sqlite3_bind_int64(query.get(), 5, std::to_underlying(id)));
  const int status = sqlite3_step(query.get());

  if (status == SQLITE_DONE) {
    return std::nullopt;
  }

  require(db.get(), status, SQLITE_ROW);
  auto *row = query.get();
  const auto *data =
      static_cast<const std::uint8_t *>(sqlite3_column_blob(row, 1));
  const auto size = sqlite3_column_bytes(row, 1);

  if (!data || size <= 0) {
    throw std::runtime_error("Missing replay input");
  }

  ReplayData replay;
  replay.chart = chart;
  replay.chartSignature =
      static_cast<std::uint32_t>(sqlite3_column_int64(row, 0));
  readPayload(replay, json::from_cbor(data, data + size));
  return replay;
}

std::optional<RankReplayScore>
rankReplayScore(const std::filesystem::path &database,
                const std::string &rankKey) {
  const auto db = openDatabase(database, false);

  if (!db) {
    return std::nullopt;
  }

  const auto query = prepare(db.get(), R"sql(
    SELECT r.score, r.grade, r.perfect, r.good, r.miss,
           s.id, s.score, s.grade, s.perfect, s.good, s.miss, r.played_at_ms
      FROM rank_replay r, json_each(r.song_replay_ids) stage
      LEFT JOIN song_replay s ON s.id = stage.value
     WHERE r.rank_key = ?1 ORDER BY stage.key
  )sql");
  bindText(query.get(), 1, rankKey);
  RankReplayScore result;
  int status;

  while ((status = sqlite3_step(query.get())) == SQLITE_ROW) {
    if (sqlite3_column_type(query.get(), 5) == SQLITE_NULL) {
      throw std::runtime_error("Missing rank song replay");
    }
    result.total = readScore(query.get(), 0);
    result.playedAt = sqlite3_column_int64(query.get(), 11);
    result.stages.push_back({ReplayId{sqlite3_column_int64(query.get(), 5)},
                             readScore(query.get(), 6)});
  }

  require(db.get(), status, SQLITE_DONE);

  if (result.stages.empty()) {
    return std::nullopt;
  }

  return result;
}

std::unordered_map<std::string, Grade>
rankReplayGrades(const std::filesystem::path &database) {
  const auto db = openDatabase(database, false);
  if (!db) {
    return {};
  }
  const auto query =
      prepare(db.get(), "SELECT rank_key, grade FROM rank_replay");
  std::unordered_map<std::string, Grade> result;
  int status;
  while ((status = sqlite3_step(query.get())) == SQLITE_ROW) {
    const auto *key =
        reinterpret_cast<const char *>(sqlite3_column_text(query.get(), 0));
    const auto *grade = sqlite3_column_text(query.get(), 1);
    result.emplace(key, static_cast<Grade>(grade[0]));
  }
  require(db.get(), status, SQLITE_DONE);
  return result;
}

ReplayScore saveReplays(const std::filesystem::path &database,
                        std::span<const Replay> replays,
                        const std::string &rankKey) {
  if (replays.empty()) {
    return {};
  }

  std::vector<std::vector<std::uint8_t>> inputs;
  std::vector<ReplayChart> charts;
  inputs.reserve(replays.size());
  charts.reserve(replays.size());
  ReplayScore total;

  for (const auto &replay : replays) {
    if (replay.data.frames.empty() ||
        replay.data.frames.size() > maxReplayFrames) {
      throw std::invalid_argument("Invalid manual replay");
    }
    inputs.push_back(json::to_cbor(writePayload(replay.data)));
    if (std::ranges::find(charts, replay.data.chart) == charts.end()) {
      charts.push_back(replay.data.chart);
    }
    total.score += replay.summary.result.score;
    total.perfect += replay.summary.result.perfect;
    total.good += replay.summary.result.good;
    total.miss += replay.summary.result.miss;
  }

  total.grade =
      Score::gradeForValue(total.score / static_cast<int>(replays.size()));

  const auto db = openDatabase(database, true);

  if (!rankKey.empty()) {
    // A replaced rank may reference charts outside the current composition.
    const auto previous = prepare(db.get(), R"sql(
      SELECT DISTINCT d.song_key, d.song_id, d.chart_id, d.chart_sha256, d.difficulty
        FROM rank_replay r, json_each(r.song_replay_ids) stage
        JOIN song_replay s ON s.id = stage.value
        JOIN replay_data d ON d.id = s.replay_data_id
       WHERE r.rank_key = ?1 AND r.score <= ?2
    )sql");
    bindText(previous.get(), 1, rankKey);
    require(db.get(), sqlite3_bind_int(previous.get(), 2, total.score));
    int status;

    while ((status = sqlite3_step(previous.get())) == SQLITE_ROW) {
      const auto text = [&](int column) {
        return reinterpret_cast<const char *>(
            sqlite3_column_text(previous.get(), column));
      };
      ReplayChart chart{text(0), text(1), text(2), text(3), text(4)};
      if (std::ranges::find(charts, chart) == charts.end()) {
        charts.push_back(std::move(chart));
      }
    }

    require(db.get(), status, SQLITE_DONE);
  }

  const auto input = prepare(db.get(), R"sql(
    INSERT INTO replay_data(song_key, chart_id, chart_sha256, difficulty,
                            song_id, chart_signature, input)
    VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7)
  )sql");
  const auto song = prepare(db.get(), R"sql(
    INSERT INTO song_replay(replay_data_id, played_at_ms, score, grade,
                            perfect, good, miss, judge_mode)
    VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)
  )sql");
  auto songIds = json::array();

  for (std::size_t i = 0; i < replays.size(); ++i) {
    const auto &replay = replays[i];
    bindChart(input.get(), replay.data.chart);
    bindText(input.get(), 5, replay.data.chart.songId);
    require(db.get(),
            sqlite3_bind_int64(input.get(), 6, replay.data.chartSignature));
    require(db.get(), sqlite3_bind_blob64(input.get(), 7, inputs[i].data(),
                                          inputs[i].size(), SQLITE_STATIC));
    require(db.get(), sqlite3_step(input.get()), SQLITE_DONE);
    const auto dataId = sqlite3_last_insert_rowid(db.get());
    require(db.get(), sqlite3_reset(input.get()));

    require(db.get(), sqlite3_bind_int64(song.get(), 1, dataId));
    require(db.get(),
            sqlite3_bind_int64(song.get(), 2, replay.summary.playedAt));
    bindScore(song.get(), 3, replay.summary.result);
    require(db.get(),
            sqlite3_bind_int(song.get(), 8,
                             static_cast<int>(replay.summary.judgeMode)));
    require(db.get(), sqlite3_step(song.get()), SQLITE_DONE);
    songIds.push_back(sqlite3_last_insert_rowid(db.get()));
    require(db.get(), sqlite3_reset(song.get()));
  }

  if (!rankKey.empty()) {
    const auto rank = prepare(db.get(), R"sql(
      INSERT OR REPLACE INTO rank_replay(
        rank_key, played_at_ms, score, grade, perfect, good, miss, song_replay_ids)
      SELECT ?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8
       WHERE NOT EXISTS (
         SELECT 1 FROM rank_replay WHERE rank_key = ?1 AND score > ?3
       )
    )sql");
    bindText(rank.get(), 1, rankKey);
    require(db.get(), sqlite3_bind_int64(rank.get(), 2,
                                         replays.front().summary.playedAt));
    bindScore(rank.get(), 3, total);
    bindText(rank.get(), 8, songIds.dump());
    require(db.get(), sqlite3_step(rank.get()), SQLITE_DONE);
  }

  trimReplays(db.get(), charts);
  exec(db.get(), "COMMIT");
  return total;
}
} // namespace dnx
