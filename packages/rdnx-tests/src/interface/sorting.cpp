#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "scenarios.h"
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
  app.setStage(0);
  app.runFor(.06);
  app.state().audio.seek(1);
  const auto position = app.state().audio.position();
  click(app, 412, 66);
  expect(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId),
         "sort button opens the four-choice popup");
  app.screenshot("menu-sort-popup.png", 1);
  click(app, 470, 213, true);
  expect(app.stage() == 0 && app.state().audio.isLooping() &&
             app.state().audio.position() > position,
         "sorting keeps the active preview playing");
  expect(app.loadSelectedChart() && app.state().currentSong == selected &&
             app.state().currentChart == chart,
         "author sort preserves selected song and difficulty");
  app.setStage(0);
  click(app, 412, 66);
  click(app, 470, 167);
  expect(app.loadSelectedChart() && app.state().currentSong == selected &&
             app.state().currentChart == chart,
         "title sort preserves selection after reordering");
  app.setStage(0);
  click(app, 947, 497);
  expect(app.state().settings.gameOptions.narrow == dnx::NarrowMode::Percent75,
         "Narrow tile enables 75 percent");
  click(app, 947, 497);
  expect(app.state().settings.gameOptions.narrow == dnx::NarrowMode::Percent50,
         "Narrow tile selects 50 percent");
  click(app, 947, 497);
  expect(app.state().settings.gameOptions.narrow == dnx::NarrowMode::Off,
         "Narrow tile returns to Off");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("sort popup and Narrow input checks passed");
  return;
}
