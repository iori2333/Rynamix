#include <chrono>
#include <cmath>
#include <fstream>
#include <print>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include <dnx/app.h>
#include <dnx/platform.h>
#include <dnx/replay.h>
#include "app.h"

namespace {
using TestDirectory = test::TempDirectory;

void write(const std::filesystem::path &path, std::string_view contents) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream output(path);
  output << contents;
  expect(output.good(), "write replay fixture");
}

} // namespace

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  TestDirectory directory;
  const auto pack = directory.path / "music" / "replay.test";
  write(pack / "package.json", R"({
    "formatVersion":1, "id":"replay.test", "name":"Replay test", "author":"Test",
    "version":"1.0", "songs":["sample"], "ranks":["test-rank"]
  })");
  write(pack / "songs/sample/song.json", R"({
    "formatVersion":1, "id":"sample", "name":"Replay Test", "author":"Test", "genre":"Test",
    "bpm":240, "duration":1, "defaultOrder":1000,
    "cover":"", "preview":"", "audio":"",
    "charts":[{"file":"maps/chart.json", "id":"replay-map","difficulty":"NORMAL","level":1}]
  })");
  constexpr std::string_view chartJson = R"({
    "song":"Replay Test", "songId":"sample", "mapId":"replay-map","difficulty":"NORMAL",
    "level":1, "barPerMin":60, "timeOffset":0, "leftRegion":0, "rightRegion":2,
    "notes":[{"m_id":0,"m_type":0,"m_time":0.30,"m_position":4.5,"m_width":1,"m_subId":-1}],
    "notesLeft":[],
    "notesRight":[
      {"m_id":1,"m_type":2,"m_time":0.25,"m_position":2,"m_width":1,"m_subId":2},
      {"m_id":2,"m_type":3,"m_time":0.55,"m_position":2,"m_width":1,"m_subId":-1}]
  })";
  write(pack / "songs/sample/maps/chart.json", chartJson);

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

  write(rankRoot / "rank.json", nlohmann::json{{"formatVersion", 1},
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
  app.setFrameMode(FrameMode::Unlimited, false);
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
  // Record at deterministic times without seeking (which cancels recording).
  auto &fixture = test::fixtureState(app);
  auto &session = fixture.session;
  session.setPlaying(true);
  PointerFrame fingers;
  using Phase = PointerFrame::Phase;
  const auto touch = [&](int id, Phase phase, float y) {
    expect(
        fingers.push({{PointerFrame::Source::Touch, PointerFrame::DeviceId{1},
                       static_cast<PointerFrame::FingerId>(id)},
                      phase,
                      .84f * canvas::width,
                      y * canvas::height,
                      0}),
        "record touch");
  };
  const auto advance = [&](double seconds) {
    session.step({fingers, seconds, 0, true, {}, {}});
    fingers.beginFrame();
  };
  touch(2, Phase::Down, .53f);
  advance(.24);
  expect(!app.judgments().track(NoteSide::Center)[0].result &&
             app.judgments().track(NoteSide::Right)[0].result ==
                 Judgment::Perfect,
         "the closer Pad receives the first overlap press");
  touch(1, Phase::Down, .85f);
  touch(1, Phase::Up, .85f);
  advance(.105);
  advance(.215);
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
  fixture.settings.gameOptions.judgeMode = JudgeMode::Strict;
  fixture.settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
  // Replay on a different output size. Recorded positions must stay in canvas
  // units.
  expect(SDL_SetWindowSize(app.state().render.window(), 640, 360),
         "resize playback window");
  expect(app.startReplay(records.front().id),
         "saved recording starts playback");
  test::waitStep(
      app, [&] { return app.stage() == Stage::Results && app.state().replay; },
      std::chrono::seconds(8), "recorded input plays through to results", .05);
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
  fixture.replay = std::move(incompatible);
  expect(!app.loadSelectedChart(), "playback checks the chart signature");
  fixture.replay.reset();
  auto wrongChart = *recorded;
  wrongChart.chart.sha256.assign(64, '0');
  fixture.replay = std::move(wrongChart);
  expect(!app.loadSelectedChart(), "playback checks the original chart bytes");
  fixture.replay.reset();

  expect(app.startReplay(ReplayId{-1}), "request an unavailable replay by ID");
  test::waitTransition(app);
  expect(app.stage() == dnx::Stage::SongSelect && !app.state().replay &&
             app.state().replayError == TextId::ReplayChartUnavailable,
         "unavailable recordings return to selection during chart loading");

  app.setStage(dnx::Stage::SongSelect);
  fixture.settings.gameOptions.autoplay.mode = AutoMode::Off;
  fixture.settings.gameOptions.bleed = true;
  // Load a dense chart through the normal loader, then restore the original
  // file.
  const auto source = pack / "songs/sample/maps/chart.json";
  auto failed = nlohmann::json::parse(chartJson);

  for (int id = 3; id < 24; ++id) {
    auto note = failed.at("notes").front();
    note["m_id"] = id;
    failed["notes"].push_back(std::move(note));
  }

  write(source, failed.dump());
  expect(app.loadSelectedChart(), "reload the failed-run fixture");
  write(source, chartJson);
  app.setStage(dnx::Stage::Gameplay);
  fixture.audio.load(test::cue);
  fixture.audio.seek(.54);
  fixture.audio.play();
  session.setPlaying(true);
  test::waitFor(
      app, [&] { return app.judgments().failed(); }, std::chrono::seconds(2),
      "bleed misses fail the chart");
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

  Replay changedChart{*recorded, records.front()};
  std::ofstream(pack / "songs/sample/maps/chart.json", std::ios::app) << '\n';
  const auto &song = app.state().library.songs[app.state().currentSong];
  changedChart.data.chart =
      app.replayChartFor(song, song.charts[app.state().currentChart]);
  expect(app.replaysFor(changedChart.data.chart).empty() &&
             !loadReplay(database, changedChart.data.chart, records.front().id),
         "a hash mismatch is hidden from both summaries and direct playback");
  app.shutdown();
  std::println("Replay recording, playback and eligibility passed");
  return 0;
}
