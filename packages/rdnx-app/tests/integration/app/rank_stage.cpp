#include "app.h"

int testMain() {
  using namespace dnx;
  using namespace std::chrono_literals;
  platform::initialize();
  test::AppFixture fixture;
  auto &app = fixture.app;
  auto &state = app.state();
  const auto &library = state.library;
  RankEntry rank{};
  rank.id = "two-songs";
  rank.name = "Two songs";
  for (int i : {0, 1}) {
    const auto &song = library.songs.at(i);
    rank.packageIndex = song.packageIndex.value();
    rank.stages.push_back({library.packages.at(rank.packageIndex).id,
                           song.id, song.charts.at(0).mapId});
  }
  state.library.ranks.push_back(std::move(rank));
  app.setStage(Stage::RankSelect);
  app.runFor(0);
  click(app, 1640, 970);
  test::waitFor(app, [&] {
    return app.stage() == Stage::Gameplay && state.session.playing();
  }, 5s, "first rank stage starts");
  expect(state.currentSong == 0 && state.rankOptions, "rank opens the first chart");
  state.audio.seek(6.5);
  test::waitFor(app, [&] {
    return state.session.ending().active();
  }, 3s, "first song reaches its ending");
  const auto health = app.judgments().health().current;
  expect(health > 0 && health < Health::baseMaximum, "misses reduce health");
  test::waitFor(app, [&] {
    return app.stage() == Stage::Gameplay && state.currentSong == 1 &&
           !app.transitioning();
  }, 6s, "second rank chart enters gameplay");
  expect(state.rankHealth == health && app.judgments().health().current == health,
         "second song draws with the health left by the first");
  expect(app.judgments().score().miss == 0 && !state.session.ending().active(),
         "second song starts with fresh judgments and no previous ending");
  app.shutdown();
  return 0;
}
