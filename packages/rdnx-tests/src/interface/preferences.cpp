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
  nlohmann::json legacy = GameOptions{};
  legacy.erase("preferBottomInOverlap");
  legacy.erase("originalFrameJudgment");
  const auto defaults = legacy.get<GameOptions>();
  expect(!defaults.preferBottomInOverlap && !defaults.originalFrameJudgment,
         "missing judgment settings default to off");
  legacy["preferClosestNote"] = false;
  const auto migrated = legacy.get<GameOptions>();
  expect(migrated.preferBottomInOverlap && !migrated.originalFrameJudgment,
         "a saved legacy overlap preference keeps its behavior");
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.06);
  app.state().settings.gameOptions.autoplay.mode = AutoMode::Off;
  click(app, 580, 497);
  click(app, 760, 497, true);
  click(app, 947, 497);
  click(app, 1130, 497, true);
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.bleed && saved.gameOptions.mirror,
         "Bleed and Mirror save immediately after selection");
  expect(saved.gameOptions.narrow == NarrowMode::Percent75 &&
             saved.gameOptions.autoplay.mode == AutoMode::LeftAuto,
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
             options.autoplay.mode == AutoMode::LeftAuto,
         "all game options restore at application startup");
  expect(options.autoplay.mode == AutoMode::LeftAuto,
         "L AUTO restores with the other game options");
  expect(std::abs(reopened.state().settings.volume - .37f) < .001f,
         "game option loading preserves the audio settings");
  reopened.setFrameMode(FrameMode::Fps60, false);
  reopened.runFor(0);
  finger(reopened, SDL_EVENT_FINGER_DOWN, 947, 497, SDL_GetTicksNS());
  reopened.runFor(0);
  finger(reopened, SDL_EVENT_FINGER_UP, 947, 497, SDL_GetTicksNS());
  reopened.runFor(.2);
  expect(ViewerSettings::load(settingsFile).gameOptions.narrow ==
             NarrowMode::Percent50,
         "a touch on the first visible frame cycles and saves restored Narrow mode");
  reopened.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("game option autosave and application restart checks passed");
  return;
}
