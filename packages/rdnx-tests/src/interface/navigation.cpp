#include "dnx/app.h"
#include "dnx/decoration_animation.h"
#include "dnx/decoration_motion.h"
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
#include <fstream>
#include <imgui.h>
#include <imgui_internal.h>
#include <print>
#include <stdexcept>
#include <string_view>

void runNavigation(dnx::App &app, const std::filesystem::path &settingsFile) {
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  expect(app.loadChartAt(sampleSong(app), 0), "the preview sample chart loads");
  app.setStage(dnx::Stage::SongSelect);
  auto &preview = app.state().audio;
  expect(preview.isPlaying() && preview.isLooping(), "song preview is playing");
  preview.seek(2);
  app.openSettings();
  expect(app.stage() == dnx::Stage::SongSelect && app.transitioning(),
         "opening settings starts with the outgoing library");
  app.openDecorations();
  app.runFor(.7);
  expect(
      app.stage() == dnx::Stage::Settings && !app.transitioning() &&
          preview.position() > 2,
      "settings fades in over the continuing preview without switching again");
  const double position = preview.position();
  app.closeSettings();
  expect(app.stage() == dnx::Stage::Settings && app.transitioning(),
         "closing settings starts with the outgoing settings");
  app.runFor(.7);
  expect(app.stage() == dnx::Stage::SongSelect && !app.transitioning() &&
             preview.isPlaying() && preview.position() > position,
         "the library fades back in without restarting the preview");
  app.runFor(.06);
  for (const auto point : std::array{SDL_Point{1220, 44}}) {
    click(app, 700, 550);
    click(app, point.x, point.y, true);
    expect(app.stage() == dnx::Stage::Settings,
           "settings touch target stays above the focused "
           "song selection window");
    click(app, 1220, 44);
    expect(app.stage() == dnx::Stage::SongSelect,
           "settings back button returns to the library");
  }
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  SDL_SetWindowSize(window, 640, 360);
  app.runFor(.1);
  click(app, 350, 275);
  click(app, 610, 22, true);
  expect(app.stage() == dnx::Stage::Settings,
         "settings touch target scales with the window");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("navigation mouse and touch checks passed");
  return;
}

void runDecorations(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  const auto fixture = settingsFile.parent_path() / settingsFile.stem();
  std::filesystem::create_directory(fixture);
  {
    std::ofstream descriptor(fixture / "decoration.json");
    descriptor
        << R"({"id":"test","titlePosition":[30,-175],"backgroundPosition":[30,20,12],
      "spriteTransforms":{"first.png":[-20,-40,40,0,0,80]},"clips":[{
      "name":"idle","sampleRate":24,"images":["first.png","second.png"],
      "frames":[["first.png",0.1],["second.png",0.1]]}],"actions":{
      "idle":{"clip":"idle","loop":true,
              "edge":{"to":"wall","at":1}},
      "wall":{"frames":[["wall-first.png",0.1],["wall-last.png",0.1]],
              "speed":-0.5,"next":"idle"}}})";
  }
  const ResourceId root("decoration-fixture");
  resources().mount(fixture, root);
  DecorationAnimation animation;
  animation.load({root / "decoration.json", {}, "Test"});
  const auto shows = [&](std::string_view file) {
    return animation.sprites().size() == 1 &&
           animation.sprites().front().image->path().ends_with(file);
  };
  expect(shows("first.png"), "a decoration starts on the first frame");
  expect(animation.anchors().title == std::array<float, 3>{30, -175, -10} &&
             animation.anchors().background == std::array<float, 3>{30, 20, 12},
         "the original character attachment point places the title");
  const auto *quad = animation.quad(*animation.sprites().front().image);
  expect(quad && *quad == DecorationQuad{-20, -40, 40, 0, 0, 80},
         "the original sprite quad is available to the preview renderer");
  animation.update(.11, true);
  expect(shows("second.png"), "authored frame durations control playback");
  animation.update(0, true, true);
  expect(shows("second.png"), "an edge transition can wait for the cycle end");
  animation.update(.10, true);
  expect(shows("wall-last.png"),
         "the reverse edge action starts on its last frame");
  animation.update(.15);
  expect(shows("wall-last.png"),
         "negative half speed keeps the last pose for twice as long");
  animation.update(.06);
  expect(shows("wall-first.png"),
         "the second pose of a reverse action is the first frame");
  animation.update(.21);
  expect(shows("first.png"),
         "the reverse one-shot returns to idle after half-speed playback");
  {
    std::ofstream descriptor(fixture / "decoration.json");
    descriptor << R"({"id":"test","layers":[{"actions":{
      "idle":{"frames":[["idle.png",0.2]],"loop":true,"transitions":[
        {"to":"hit","at":0.5,"when":[["Collision",true]]},
        {"to":"move","when":[["Moving",true]]}]},
      "hit":{"frames":[["hit.png",0.2]],"transitions":[{"to":"idle","at":1}]},
      "move":{"frames":[["move.png",0.04]],"loop":true,"transitions":[
        {"to":"idle","at":0,"when":[["Moving",false]]}]}},
      "start":"idle"},{"actions":{
      "idle":{"frames":[["ribbon.png",0.2]],"loop":true,"transitions":[
        {"to":"hit","at":0.5,"when":[["Collision",true]]}]},
      "hit":{"frames":[["ribbon-hit.png",0.2]],"transitions":[{"to":"idle","at":1}]}},
      "start":"idle"}]})";
  }
  animation.load({root / "decoration.json", {}, "Test"});
  const auto showsLayers = [&](std::string_view body, std::string_view ribbon) {
    const auto sprites = animation.sprites();
    return sprites.size() == 2 && sprites[0].image->path().ends_with(body) &&
           sprites[1].image->path().ends_with(ribbon);
  };
  animation.update(.03, false, true);
  expect(showsLayers("idle.png", "ribbon.png"),
         "a collision waits until the Animator exit time");
  animation.update(.08);
  expect(showsLayers("hit.png", "ribbon-hit.png"),
         "both Animator layers consume the same pending collision");
  animation.update(.21);
  animation.update(.12);
  expect(showsLayers("idle.png", "ribbon.png"),
         "a consumed collision does not trigger again on the next cycle");
  animation.update(0, true);
  expect(showsLayers("move.png", "ribbon.png"),
         "a moving state can start independently of a collision");
  animation.update(.03, false);
  expect(showsLayers("move.png", "ribbon.png"),
         "a zero exit time waits for the looping state to reach its boundary");
  animation.update(.02, false);
  expect(showsLayers("idle.png", "ribbon.png"),
         "the movement pose ends at the next cycle after stopping");
  std::filesystem::remove(fixture / "decoration.json");
  std::filesystem::remove(fixture);

  DecorationMotion motion({320, 300}, {0, 0}, {640, 600});
  const auto move = [&](PointerInput::Phase phase, float x,
                        Uint64 milliseconds) {
    return motion.process(
        {{PointerInput::Source::Touch, PointerInput::DeviceId{1},
          PointerInput::FingerId{1}},
         phase,
         x,
         300,
         milliseconds * SDL_NS_PER_MS},
        true);
  };
  const float wall = 640 - 150 * DecorationMotion::worldScale;
  expect(move(PointerInput::Phase::Down, 320, 10) &&
             move(PointerInput::Phase::Move, wall, 70) &&
             motion.takeCollision() && !motion.moving(),
         "touching the wall under a drag triggers contact without a throw");
  move(PointerInput::Phase::Move, wall + 20, 80);
  expect(!motion.takeCollision(),
         "dragging along the same wall does not retrigger");
  move(PointerInput::Phase::Up, wall + 20, 90);
  expect(motion.moving(), "a fast release starts the movement state");
  motion.update(.01);
  expect(motion.origin().x < wall && !motion.takeCollision(),
         "rebounding from an existing contact does not trigger a second hit");
  motion.update(1);
  expect(!motion.moving(),
         "dropping below the original threshold stops movement");

  const auto &catalog = app.state().library.decorations;
  const auto background = slotIndex(DecorationSlot::Background);
  expect(!catalog[background].empty(), "the packaged background catalog loads");
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.1);
  click(app, 1140, 44, true);
  expect(app.stage() == Stage::Decorations, "the library opens decorations");
  click(app, 1196, 325, true);
  const auto chosen = app.state().settings.decorations.paths[background];
  expect(std::ranges::any_of(catalog[background],
                             [&](const auto &entry) {
                               return entry.descriptor.path() == chosen;
                             }),
         "the picker selects an entry from the packaged catalog");
  expect(ViewerSettings::load(settingsFile).decorations.paths[background] ==
             chosen,
         "decoration selection survives settings serialization");
  click(app, 1220, 44, true);
  expect(app.stage() == Stage::SongSelect,
         "closing decorations restores selection");
  app.shutdown();
  std::filesystem::remove(settingsFile);
}
