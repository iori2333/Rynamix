#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/note_renderer.h"
#include "dnx/stage_gameplay.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "dnx/ui_text.h"
#include "scenarios.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <imgui.h>
#include <imgui_internal.h>
#include <print>
#include <stdexcept>
#include <string_view>

namespace {
constexpr float languageRowHeight = 100;

ImGuiWindow &scrollWindow(std::string_view name) {
  for (auto *window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active &&
        std::string_view(window->Name).find(name) != std::string_view::npos &&
        window->ScrollMax.y > 0) {
      return *window;
    }
  }
  throw std::runtime_error(std::format("Scrollable window '{}' missing", name));
}

void exerciseTouchUi(dnx::App &app) {
  app.runFor(.1);
  app.runFor(0);
  auto &songs = scrollWindow("/##songs");
  ImGui::SetScrollY(&songs, 0);
  app.runFor(0);
  const auto song = app.state().settings.librarySelection.songKey;
  auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 200, 520, now - 61 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 200, 468, now - 41 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 200, 412, now - 21 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 200, 412, now);
  app.runFor(0);
  const auto onRelease = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y > onRelease + 20,
         "the song list keeps scrolling after a finger fling");
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 200, 412, now);
  finger(app, SDL_EVENT_FINGER_UP, 200, 412, now);
  app.runFor(0);
  const auto stopped = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y == stopped &&
             app.state().settings.librarySelection.songKey == song,
         "a swipe or a tap to stop inertia never selects a song");

  app.setStage(dnx::Stage::Settings);
  app.runFor(.08);
  auto &settings = scrollWindow("/##settingsOptions");
  const float percent = app.state().settings.gameplayBackgroundTransparency;
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 336 + languageRowHeight,
         now - 60 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 315, 210 + languageRowHeight,
         now - 30 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 315, 210 + languageRowHeight, now);
  app.runFor(.06);
  expect(settings.Scroll.y > 60 &&
             app.state().settings.gameplayBackgroundTransparency == percent,
         "a vertical swipe starting on a slider scrolls without editing it");

  app.touchUi().cancel();
  ImGui::SetScrollY(&settings, 0);
  app.runFor(.06);
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 336 + languageRowHeight, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 850, 343 + languageRowHeight,
         now + 20 * SDL_NS_PER_MS);
  app.runFor(.06);
  finger(app, SDL_EVENT_FINGER_UP, 850, 343 + languageRowHeight,
         SDL_GetTicksNS());
  app.runFor(.06);
  expect(settings.Scroll.y == 0 &&
             app.state().settings.gameplayBackgroundTransparency > .65f,
         "a horizontal slider drag edits its value without scrolling");
}
} // namespace

void runDisplay(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  exerciseTouchUi(app);
  click(app, 300, 336 + languageRowHeight, true);
  const float transparency =
      app.state().settings.gameplayBackgroundTransparency;
  expect(transparency > .15f && transparency < .3f,
         "background transparency slider accepts touch");
  expect(std::abs(
             ViewerSettings::load(settingsFile).gameplayBackgroundTransparency -
             transparency) < .001f,
         "background transparency persists after editing");
  click(app, 930, 429 + languageRowHeight, true);
  expect(!app.state().settings.apFcIndicator, "AP/FC switch accepts touch");
  ImGui::SetScrollY(&scrollWindow("/##settingsOptions"), languageRowHeight);
  app.runFor(.06);
  click(app, 632, 526);
  expect(app.state().settings.particleDetail == ParticleDetail::Less,
         "reduced particle option accepts mouse input");
  auto saved = ViewerSettings::load(settingsFile);
  expect(!saved.apFcIndicator && saved.particleDetail == ParticleDetail::Less,
         "display options persist together");
  expect(!saved.showMeasureGuides, "measure guides start off");
  app.state().settings.showMeasureGuides = true;
  app.saveSettings();
  expect(ViewerSettings::load(settingsFile).showMeasureGuides,
         "the measure guide preference survives saving and loading");
  click(app, 1030, 526, true);
  expect(app.state().settings.particleDetail == ParticleDetail::Off,
         "particle off option accepts touch");
  click(app, 1135, 654);
  saved = ViewerSettings::load(settingsFile);
  expect(saved.apFcIndicator && saved.particleDetail == ParticleDetail::More,
         "restore defaults resets both display options");
  expect(saved.chainCenterPattern,
         "Chain center artwork is enabled by default");
  expect(!saved.showMeasureGuides, "restore defaults turns measure guides off");
  SDL_Event motion{};
  motion.type = SDL_EVENT_MOUSE_MOTION;
  motion.motion.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  motion.motion.x = 800;
  motion.motion.y = 450;
  SDL_PushEvent(&motion);
  app.runFor(.06);
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  wheel.wheel.y = -16;
  SDL_PushEvent(&wheel);
  app.runFor(.2);
  click(app, 300, 492, true);
  const float hitVolume = app.state().settings.hitSoundVolume;
  expect(hitVolume > .15f && hitVolume < .3f,
         "sound volume slider accepts touch after scrolling");
  expect(std::abs(ViewerSettings::load(settingsFile).hitSoundVolume -
                  hitVolume) < .001f,
         "sound volume is saved independently");
  expect(app.state().settings.gameOptions.preferClosestTapInLane,
         "nearest Tap priority starts enabled");
  click(app, 930, 126, true);
  saved = ViewerSettings::load(settingsFile);
  expect(!app.state().settings.gameOptions.preferClosestTapInLane &&
             !saved.gameOptions.preferClosestTapInLane,
         "nearest Tap priority can be turned off and saved");
  click(app, 335, 256, true);
  saved = ViewerSettings::load(settingsFile);
  expect(app.state().settings.gameOptions.preferBottomInOverlap &&
             saved.gameOptions.preferBottomInOverlap,
         "bottom priority can be enabled and saved");
  click(app, 1135, 654);
  saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.preferClosestTapInLane &&
             !saved.gameOptions.preferBottomInOverlap,
         "restore defaults resets Tap and bottom priority");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("display settings persistence and touch scrolling "
               "checks passed");
  return;
}
