#include "scenarios.h"
#include <cmath>
#include <print>

void runPreferences(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.06);
  expect(app.state().settings.gameOptions.autoplay.mode == AutoMode::Off,
         "new settings start with Auto off");
  expect(app.state().settings.gameOptions.characterHealth,
         "character health starts enabled");
  click(app, 580, 483, true);
  expect(!ViewerSettings::load(settingsFile).gameOptions.characterHealth,
         "Character uses the first tile on the second row and saves OFF");
  click(app, 760, 483);
  click(app, 760, 421, true);
  click(app, 947, 421);
  click(app, 1130, 421, true);
  click(app, 1130, 483, true);
  click(app, 947, 483);
  expect(ViewerSettings::load(settingsFile).gameOptions.judgeMode ==
             JudgeMode::Fixed,
         "Judge cycles from Default to Fixed and saves");
  click(app, 947, 483, true);
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.bleed && saved.gameOptions.mirror,
         "Bleed and Mirror save immediately after selection");
  expect(saved.gameOptions.accel, "Accel saves immediately from touch input");
  expect(saved.gameOptions.narrow == NarrowMode::Percent75 &&
             saved.gameOptions.autoplay.mode == AutoMode::FullAuto,
         "Selecting Narrow and FULL saves both options immediately");
  expect(saved.gameOptions.judgeMode == JudgeMode::Strict,
         "Judge cycles from Fixed to Strict and saves");
  expect(app.loadSelectedChart(), "the selected chart is available");
  auto &state = app.state();
  expect(std::abs(state.windows.perfectSec(state.chart.barPerMin) - .040f) <
             .00001f,
         "loading gameplay applies the selected Judge mode");
  const bool hasBga = !state.library.songs.at(state.currentSong)
                           .charts.at(state.currentChart)
                           .media.bga.empty();
  auto &background = state.settings.gameOptions.backgroundDisplay;
  background = BackgroundDisplay::Off;
  click(app, 580, 421);
  expect(background ==
             (hasBga ? BackgroundDisplay::Bga : BackgroundDisplay::Image),
         "the first row cycles to the first available background");
  if (hasBga) {
    click(app, 580, 421);
    expect(background == BackgroundDisplay::Image,
           "background switches to IMAGE");
  }
  click(app, 580, 421);
  expect(background == BackgroundDisplay::Off, "background returns to OFF");
  app.state().settings.volume = .37f;
  app.applySettings(true);
  expect(ViewerSettings::load(settingsFile).gameOptions.mirror,
         "saving global settings preserves game options");
  app.shutdown();
  App reopened;
  expect(reopened.init(dnx::ResourceId("packages/index.json"), settingsFile,
                       settingsFile.parent_path() / "music"),
         "application reopens with the saved preferences");
  const auto &options = reopened.state().settings.gameOptions;
  expect(options.bleed && options.mirror && options.accel &&
             !options.characterHealth &&
             options.narrow == NarrowMode::Percent75 &&
             options.autoplay.mode == AutoMode::FullAuto &&
             options.judgeMode == JudgeMode::Strict,
         "all game options restore at application startup");
  expect(std::abs(reopened.state().settings.volume - .37f) < .001f,
         "game option loading preserves the audio settings");
  reopened.setFrameMode(FrameMode::Fps60, false);
  reopened.runFor(0);
  finger(reopened, SDL_EVENT_FINGER_DOWN, 947, 421, SDL_GetTicksNS());
  reopened.runFor(0);
  finger(reopened, SDL_EVENT_FINGER_UP, 947, 421, SDL_GetTicksNS());
  reopened.runFor(.2);
  expect(ViewerSettings::load(settingsFile).gameOptions.narrow ==
             NarrowMode::Percent50,
         "a touch on the first visible frame cycles and saves restored Narrow "
         "mode");
  click(reopened, 947, 483);
  expect(ViewerSettings::load(settingsFile).gameOptions.judgeMode ==
             JudgeMode::Default,
         "the restored Strict option cycles back to Default");
  click(reopened, 580, 483);
  expect(ViewerSettings::load(settingsFile).gameOptions.characterHealth,
         "Character cycles back to ON and saves");
  reopened.setStage(dnx::Stage::Settings);
  reopened.runFor(0);
  click(reopened, 1135, 654);
  expect(ViewerSettings::load(settingsFile).gameOptions.autoplay.mode ==
             AutoMode::Off,
         "resetting settings turns Auto off");
  reopened.shutdown();
  std::println("game option autosave and application restart checks passed");
  return;
}
