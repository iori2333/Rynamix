#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "scenarios.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <imgui.h>
#include <print>
#include <stdexcept>
#include <string_view>

void runSorting(dnx::App &app, const std::filesystem::path &settingsFile) {
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  expect(app.loadSelectedChart(), "default library selection loads");
  const int selected = app.state().currentSong,
            chart = app.state().currentChart;
  expect(app.state().library.songs[selected].defaultOrder ==
             std::ranges::max_element(app.state().library.songs, {},
                                      &dnx::SongEntry::defaultOrder)
                 ->defaultOrder,
         "Dynamix default order comes from the original SongList Index");
  app.setStage(dnx::Stage::SongSelect);
  app.runFor(.06);
  app.state().audio.seek(1);
  const auto position = app.state().audio.position();
  click(app, 412, 66);
  expect(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId),
         "sort button opens the four-choice popup");
  click(app, 470, 213, true);
  expect(app.stage() == dnx::Stage::SongSelect && app.state().audio.isLooping() &&
             app.state().audio.position() > position,
         "sorting keeps the active preview playing");
  expect(app.loadSelectedChart() && app.state().currentSong == selected &&
             app.state().currentChart == chart,
         "author sort preserves selected song and difficulty");
  app.setStage(dnx::Stage::SongSelect);
  click(app, 412, 66);
  click(app, 470, 167);
  expect(app.loadSelectedChart() && app.state().currentSong == selected &&
             app.state().currentChart == chart,
         "title sort preserves selection after reordering");
  app.setStage(dnx::Stage::SongSelect);
  click(app, 947, 421);
  expect(app.state().settings.gameOptions.narrow == dnx::NarrowMode::Percent75,
         "Narrow tile enables 75 percent");
  click(app, 947, 421);
  expect(app.state().settings.gameOptions.narrow == dnx::NarrowMode::Percent50,
         "Narrow tile selects 50 percent");
  click(app, 947, 421);
  expect(app.state().settings.gameOptions.narrow == dnx::NarrowMode::Off,
         "Narrow tile returns to Off");

  auto &songs = app.state().library.songs;
  auto nameFixture = [&](const char *id, const char *name) -> dnx::SongEntry & {
    const auto song = std::ranges::find(songs, id, &dnx::SongEntry::id);
    expect(song != songs.end(), "difficulty selection fixture exists");
    song->name = name;
    return *song;
  };
  nameFixture("_song_hemisphere", "Difficulty Carry A");
  auto &second = nameFixture("_song_Invaded", "Difficulty Carry B");
  nameFixture("_song_AnotherWorld", "Difficulty Carry C");
  const auto mega =
      std::ranges::find(second.charts, "MEGA", &dnx::ChartRef::difficulty);
  expect(mega != second.charts.end(), "second fixture offers MEGA");
  std::rotate(second.charts.begin(), mega, second.charts.end());

  auto &io = ImGui::GetIO();
  click(app, 170, 66);
  io.AddInputCharactersUTF8("Difficulty Carry");
  app.runFor(.15);
  click(app, 1000, 303);
  expect(app.state().settings.librarySelection.chartId == "_map_hemisphere_M",
         "the first song selects MEGA");
  click(app, 100, 242, true);
  expect(app.state().settings.librarySelection.chartId == "_map_Invaded_M",
         "switching songs retains the difficulty at a different chart index");

  click(app, 170, 66);
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  io.AddKeyEvent(ImGuiKey_A, true);
  app.runFor(.12);
  io.AddKeyEvent(ImGuiKey_A, false);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  io.AddInputCharactersUTF8("Difficulty Carry C");
  app.runFor(.15);
  expect(app.state().settings.librarySelection.chartId == "_map_AnotherWorld_N",
         "search selects the lowest available difficulty when MEGA is absent");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("sort popup and Narrow input checks passed");
  return;
}
