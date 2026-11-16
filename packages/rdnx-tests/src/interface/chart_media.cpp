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
  app.setStage(0);
  app.runFor(.08);
  const auto before = app.state().audio.position();
  SDL_Event event{};
  event.type = SDL_EVENT_KEY_DOWN;
  event.key.key = SDLK_RIGHT;
  event.key.down = true;
  SDL_PushEvent(&event);
  app.runFor(.12);
  expect(app.state().audio.isLooping() && app.state().audio.position() > before,
         "switching difficulty preserves an unchanged shared preview");
  expect(app.loadSelectedChart() && app.state().currentChart == 1,
         "keyboard difficulty selection uses the corresponding chart media");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("Set Free B/N/H audio and shared preview checks passed");
}
