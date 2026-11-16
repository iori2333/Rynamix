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

void runPreferences(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.06);
  app.state().settings.gameOptions.autoplay.testSeed = 1234;
  app.state().settings.gameOptions.autoplay.testWeights = {70, 20, 10};
  click(app, 580, 497);
  click(app, 760, 497, true);
  click(app, 947, 497);
  click(app, 1130, 497, true);
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.bleed && saved.gameOptions.mirror,
         "Bleed and Mirror save immediately after selection");
  expect(saved.gameOptions.narrow == NarrowMode::Percent75 &&
             saved.gameOptions.autoplay.mode == AutoMode::Test,
         "Narrow and AUTO mode save immediately after selection");
  app.state().settings.volume = .37f;
  app.applySettings(true);
  expect(ViewerSettings::load(settingsFile).gameOptions.mirror,
         "saving global settings preserves game options");
  app.shutdown();
  App reopened;
  expect(reopened.init(dnx::ResourceId("packages/index.json"), settingsFile),
         "application reopens with the saved preferences");
  const auto &options = reopened.state().settings.gameOptions;
  expect(options.bleed && options.mirror &&
             options.narrow == NarrowMode::Percent75 &&
             options.autoplay.mode == AutoMode::Test,
         "all game options restore at application startup");
  expect(options.autoplay.testSeed == 1234 &&
             options.autoplay.testWeights == std::array{70., 20., 10.},
         "TEST parameters restore with its mode");
  expect(std::abs(reopened.state().settings.volume - .37f) < .001f,
         "game option loading preserves the audio settings");
  reopened.setFrameMode(FrameMode::Fps60, false);
  reopened.runFor(.06);
  click(reopened, 947, 497, true);
  expect(ViewerSettings::load(settingsFile).gameOptions.narrow ==
             NarrowMode::Percent50,
         "restored Narrow mode cycles and saves from its loaded value");
  reopened.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("game option autosave and application restart checks passed");
  return;
}
