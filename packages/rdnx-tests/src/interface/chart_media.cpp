#include "scenarios.h"
#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <print>

void runChartMedia(dnx::App &app, const std::filesystem::path &settingsFile) {
  const auto &songs = app.state().library.songs;
  const auto found =
      std::ranges::find(songs, "_song_setfree", &dnx::SongEntry::id);
  expect(found != songs.end(), "Set Free is in the built-in package");
  const auto index = static_cast<int>(found - songs.begin());
  for (std::size_t chart = 0; chart < found->charts.size(); ++chart) {
    expect(app.loadChartAt(index, static_cast<int>(chart)),
           "Set Free chart loads");
    const auto &ref = found->charts[chart];
    const double expected = ref.difficulty == "BASIC"    ? 108.192
                            : ref.difficulty == "NORMAL" ? 111.792
                                                         : 109.488;
    expect(std::abs(app.state().audio.duration() - expected) < .002,
           "Set Free uses its original difficulty-specific audio clip");
    expect(std::abs(ref.media.duration - expected) < .002,
           "displayed duration matches the selected audio clip");
  }
  expect(app.loadChartAt(index, 0), "shared-preview sample loads");
  expect(app.loadChartAt(index, 1) && app.state().currentChart == 1,
         "the shared-preview difficulty uses its own chart media");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("Set Free B/N/H audio and shared preview checks passed");
}
