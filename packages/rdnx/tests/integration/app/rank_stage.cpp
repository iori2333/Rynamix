#include "app.h"

int testMain() {
  using namespace dnx;
  using namespace std::chrono_literals;
  platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  auto &state = test::fixtureState(app);
  const auto &library = state.library;
  RankEntry rank{};
  rank.id = "two-songs";
  rank.name = "Two songs";

  for (int i : {0, 1}) {
    const auto &song = library.songs.at(i);
    rank.packageIndex = song.packageIndex.value();
    rank.stages.push_back({library.packages.at(rank.packageIndex).id, song.id,
                           song.charts.at(0).mapId});
  }

  const auto &song = library.songs.front();
  rank.preview = library.resolve(song, song.charts.front().media.preview);
  state.library.ranks.push_back(std::move(rank));
  app.runFor(0);
  click(app, 1560, 89);
  expect(app.stage() == Stage::RankSelect, "trophy opens rank selection");
  click(app, 1560, 89);
  expect(app.stage() == Stage::SongSelect, "playlist opens song selection");
  click(app, 1560, 89);
  expect(app.stage() == Stage::RankSelect,
         "the same control switches back to ranks");
  click(app, 900, 500);
  const auto visit = [&](float x, Stage destination) {
    state.audio.seek(2);
    click(app, x, 89);
    expect(app.stage() == destination,
           "rank navigation opens the requested menu");
    click(app, 1800, 89);
    expect(app.stage() == Stage::RankSelect,
           "closing the menu returns to rank selection");
    expect(state.audio.isPlaying() && state.audio.position() >= 1.9,
           "the rank preview continues across a menu visit");
  };
  visit(1680, Stage::Decorations);
  visit(1800, Stage::Settings);
  click(app, 1640, 970);
  test::waitStep(
      app,
      [&] { return app.stage() == Stage::Gameplay && state.session.playing(); },
      5s, "first rank stage starts");
  expect(state.currentSong == 0 && state.rankOptions,
         "rank opens the first chart");
  state.audio.seek(std::max(0.0, state.audio.duration() - .05));
  test::waitFor(
      app, [&] { return state.session.ending().active(); }, 3s,
      "first song reaches its ending");
  const auto health = app.judgments().health().current;
  expect(health > 0 && health < Health::baseMaximum, "misses reduce health");
  test::waitStep(
      app,
      [&] {
        return app.stage() == Stage::Gameplay && state.currentSong == 1 &&
               !app.transitioning();
      },
      6s, "second rank chart enters gameplay");
  expect(state.rankHealth == health &&
             app.judgments().health().current == health,
         "second song draws with the health left by the first");
  expect(app.judgments().score().miss == 0 && !state.session.ending().active(),
         "second song starts with fresh judgments and no previous ending");
  app.shutdown();
  return 0;
}
