#include "dnx/replay.h"
#include "dnx/pathutil.h"
#include <cmath>
#include <memory>
#include <nlohmann/json.hpp>
#include <picosha2.h>
#include <sqlite3.h>
#include <stdexcept>
#include <utility>

namespace dnx {
namespace {
using nlohmann::json;
using Database = std::unique_ptr<sqlite3, decltype(&sqlite3_close)>;
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;

constexpr int payloadVersion = 3;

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
    exec(db, R"sql(
      CREATE TABLE IF NOT EXISTS replay (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        song_key TEXT NOT NULL,
        song_id TEXT NOT NULL,
        chart_id TEXT NOT NULL,
        chart_sha256 TEXT NOT NULL CHECK(length(chart_sha256) = 64),
        difficulty TEXT NOT NULL,
        played_at_ms INTEGER NOT NULL CHECK(played_at_ms BETWEEN 0 AND 9223372036854),
        score INTEGER NOT NULL CHECK(score BETWEEN 0 AND 1000000),
        grade TEXT NOT NULL CHECK(length(grade) = 1),
        perfect INTEGER NOT NULL CHECK(perfect >= 0),
        good INTEGER NOT NULL CHECK(good >= 0),
        miss INTEGER NOT NULL CHECK(miss >= 0),
        judgment_signature INTEGER NOT NULL,
        judge_mode INTEGER NOT NULL CHECK(judge_mode BETWEEN 0 AND 2)
      );
      CREATE INDEX IF NOT EXISTS replay_rank ON replay
        (song_key, chart_id, chart_sha256, difficulty, score DESC,
         played_at_ms DESC, id DESC);
      CREATE TABLE IF NOT EXISTS replay_input (
        id INTEGER PRIMARY KEY REFERENCES replay(id) ON DELETE CASCADE,
        version INTEGER NOT NULL,
        payload BLOB NOT NULL
      );
    )sql");
  }
  // The caller commits writes after both ranking metadata and input are
  // updated.
  return connection;
}

ReplaySummary readSummary(sqlite3_stmt *row) {
  const auto *grade = sqlite3_column_text(row, 3);
  if (!grade || !grade[0]) {
    throw std::runtime_error("Invalid replay grade");
  }
  return {ReplayId{sqlite3_column_int64(row, 0)},
          sqlite3_column_int64(row, 1),
          {sqlite3_column_int(row, 2), sqlite3_column_int(row, 4),
           sqlite3_column_int(row, 5), sqlite3_column_int(row, 6),
           static_cast<Grade>(grade[0])},
          static_cast<JudgeMode>(sqlite3_column_int(row, 7))};
}

json writePayload(const Replay &replay) {
  auto frames = json::array();
  for (const auto &frame : replay.frames) {
    auto events = json::array();
    for (const auto &e : frame.events) {
      events.push_back({e.id.source == PointerInput::Source::Touch,
                        std::to_underlying(e.id.device),
                        std::to_underlying(e.id.finger),
                        static_cast<int>(e.phase), e.x, e.y, e.timestamp});
    }
    auto active = json::array();
    for (const auto &p : frame.active) {
      active.push_back({p.id.source == PointerInput::Source::Touch,
                        std::to_underlying(p.id.device),
                        std::to_underlying(p.id.finger), p.x, p.y});
    }
    frames.push_back({frame.bars, frame.dt, frame.interactive, frame.playing,
                      std::move(events), std::move(active)});
  }
  return {{"rate", replay.rate}, {"frames", std::move(frames)}};
}

PointerInput::Id readPointerId(const json &data) {
  return {data.at(0).get<bool>() ? PointerInput::Source::Touch
                                : PointerInput::Source::Mouse,
          data.at(1).get<PointerInput::DeviceId>(),
          data.at(2).get<PointerInput::FingerId>()};
}

void readPayload(Replay &result, const json &data) {
  data.at("rate").get_to(result.rate);
  const auto &frames = data.at("frames");
  if (!frames.is_array() || frames.empty() || frames.size() > maxReplayFrames ||
      !std::isfinite(result.rate) || result.rate <= 0) {
    throw std::runtime_error("Invalid replay data");
  }
  result.frames.reserve(frames.size());
  for (const auto &value : frames) {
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
      const auto phase = e.at(3).get<int>();
      const auto x = e.at(4).get<float>(), y = e.at(5).get<float>();
      if (phase < 0 || phase > static_cast<int>(PointerInput::Phase::Cancel) ||
          !std::isfinite(x) || !std::isfinite(y)) {
        throw std::runtime_error("Invalid replay input event");
      }
      frame.events.push_back({readPointerId(e),
                              static_cast<PointerInput::Phase>(phase), x, y,
                              e.at(6).get<Uint64>()});
    }
    for (const auto &p : value.at(5)) {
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
  return SDL_crc32(0, bytes.data(), bytes.size());
}

std::string replayChartHash(std::span<const std::uint8_t> chartBytes) {
  return picosha2::hash256_hex_string(chartBytes.begin(), chartBytes.end());
}

bool createReplayDatabaseIfMissing(const std::filesystem::path &database) {
  if (std::filesystem::exists(database)) {
    return false;
  }
  const auto db = openDatabase(database, true);
  exec(db.get(), "COMMIT");
  return true;
}

bool hasReplayCandidates(const std::filesystem::path &database,
                         const ReplayChart &chart) {
  const auto db = openDatabase(database, false);
  if (!db) {
    return false;
  }
  const auto query = prepare(db.get(), R"sql(
    SELECT 1 FROM replay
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
    SELECT id, played_at_ms, score, grade, perfect, good, miss, judge_mode
      FROM replay
     WHERE song_key = ?1 AND chart_id = ?2 AND chart_sha256 = ?3 AND difficulty = ?4
     ORDER BY score DESC, played_at_ms DESC, id DESC LIMIT 5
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

std::optional<Replay> loadReplay(const std::filesystem::path &database,
                                 const ReplayChart &chart, ReplayId id) {
  const auto db = openDatabase(database, false);
  if (!db) {
    return std::nullopt;
  }
  const auto query = prepare(db.get(), R"sql(
    SELECT r.id, r.played_at_ms, r.score, r.grade, r.perfect, r.good,
           r.miss, r.judge_mode, r.judgment_signature, i.version, i.payload
      FROM replay r JOIN replay_input i ON i.id = r.id
     WHERE r.song_key = ?1 AND r.chart_id = ?2 AND r.chart_sha256 = ?3
       AND r.difficulty = ?4 AND r.id = ?5
  )sql");
  bindChart(query.get(), chart);
  require(db.get(), sqlite3_bind_int64(query.get(), 5, std::to_underlying(id)));
  const int status = sqlite3_step(query.get());
  if (status == SQLITE_DONE) {
    return std::nullopt;
  }
  require(db.get(), status, SQLITE_ROW);
  const int version = sqlite3_column_int(query.get(), 9);
  if (version != payloadVersion) {
    throw std::runtime_error("Unsupported replay input version");
  }
  const auto *data =
      static_cast<const std::uint8_t *>(sqlite3_column_blob(query.get(), 10));
  const auto size = sqlite3_column_bytes(query.get(), 10);
  if (!data || size <= 0) {
    throw std::runtime_error("Missing replay input");
  }
  Replay replay;
  replay.chart = chart;
  replay.summary = readSummary(query.get());
  replay.chartSignature =
      static_cast<std::uint32_t>(sqlite3_column_int64(query.get(), 8));
  readPayload(replay, json::from_cbor(data, data + size));
  return replay;
}

void saveReplay(const std::filesystem::path &database, const Replay &replay) {
  if (replay.frames.empty() || replay.frames.size() > maxReplayFrames) {
    throw std::invalid_argument("Invalid manual replay");
  }
  const auto data = json::to_cbor(writePayload(replay));
  const auto db = openDatabase(database, true);
  const auto insert = prepare(db.get(), R"sql(
    INSERT INTO replay(song_key, chart_id, chart_sha256, difficulty, song_id,
                       played_at_ms, score, grade, perfect, good, miss,
                       judgment_signature, judge_mode)
    VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13)
  )sql");
  bindChart(insert.get(), replay.chart);
  bindText(insert.get(), 5, replay.chart.songId);
  const auto &summary = replay.summary;
  require(db.get(), sqlite3_bind_int64(insert.get(), 6, summary.playedAt));
  require(db.get(), sqlite3_bind_int(insert.get(), 7, summary.result.score));
  bindText(insert.get(), 8,
           std::string(1, std::to_underlying(summary.result.grade)));
  require(db.get(), sqlite3_bind_int(insert.get(), 9, summary.result.perfect));
  require(db.get(), sqlite3_bind_int(insert.get(), 10, summary.result.good));
  require(db.get(), sqlite3_bind_int(insert.get(), 11, summary.result.miss));
  require(db.get(),
          sqlite3_bind_int64(insert.get(), 12, replay.chartSignature));
  require(db.get(),
          sqlite3_bind_int(insert.get(), 13, static_cast<int>(summary.judgeMode)));
  require(db.get(), sqlite3_step(insert.get()), SQLITE_DONE);

  const auto input =
      prepare(db.get(), "INSERT INTO replay_input VALUES(?1, ?2, ?3)");
  require(db.get(), sqlite3_bind_int64(input.get(), 1,
                                       sqlite3_last_insert_rowid(db.get())));
  require(db.get(), sqlite3_bind_int(input.get(), 2, payloadVersion));
  require(db.get(), sqlite3_bind_blob64(input.get(), 3, data.data(),
                                        data.size(), SQLITE_STATIC));
  require(db.get(), sqlite3_step(input.get()), SQLITE_DONE);

  const auto trim = prepare(db.get(), R"sql(
    DELETE FROM replay WHERE id IN (
      SELECT id FROM replay
       WHERE song_key = ?1 AND chart_id = ?2 AND chart_sha256 = ?3 AND difficulty = ?4
       ORDER BY score DESC, played_at_ms DESC, id DESC LIMIT -1 OFFSET 5
    )
  )sql");
  bindChart(trim.get(), replay.chart);
  require(db.get(), sqlite3_step(trim.get()), SQLITE_DONE);
  exec(db.get(), "COMMIT");
}
} // namespace dnx
