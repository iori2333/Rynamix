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
#include <fstream>
#include <format>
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
  expect(app.stage() == dnx::Stage::Settings && !app.transitioning() && preview.position() > 2,
         "settings fades in over the continuing preview without switching again");
  const double position = preview.position();
  app.closeSettings();
  expect(app.stage() == dnx::Stage::Settings && app.transitioning(),
         "closing settings starts with the outgoing settings");
  app.runFor(.7);
  expect(app.stage() == dnx::Stage::SongSelect && !app.transitioning() && preview.isPlaying() &&
             preview.position() > position,
         "the library fades back in without restarting the preview");
  app.runFor(.06);
  for (const auto point : std::array{SDL_Point{1196, 28}, SDL_Point{1244, 68},
                                     SDL_Point{1220, 44}}) {
    click(app, 700, 550);
    click(app, point.x, point.y, true);
    expect(app.stage() == dnx::Stage::Settings, "settings touch target stays above the focused "
                             "song selection window");
    click(app, 1220, 44);
    expect(app.stage() == dnx::Stage::SongSelect, "settings back button returns to the library");
  }
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  SDL_SetWindowSize(window, 640, 360);
  app.runFor(.1);
  click(app, 350, 275);
  click(app, 610, 22, true);
  expect(app.stage() == dnx::Stage::Settings, "settings touch target scales with the window");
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
    descriptor << R"({"id":"test","titlePosition":[30,-175],"backgroundPosition":[30,20,12],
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
  expect(shows("wall-last.png"), "the reverse edge action starts on its last frame");
  animation.update(.15);
  expect(shows("wall-last.png"), "negative half speed keeps the last pose for twice as long");
  animation.update(.06);
  expect(shows("wall-first.png"), "the second pose of a reverse action is the first frame");
  animation.update(.21);
  expect(shows("first.png"), "the reverse one-shot returns to idle after half-speed playback");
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
  const auto move = [&](PointerInput::Phase phase, float x, Uint64 milliseconds) {
    return motion.process({{PointerInput::Source::Touch, PointerInput::DeviceId{1},
                            PointerInput::FingerId{1}}, phase, x, 300,
                           milliseconds * SDL_NS_PER_MS},
                          true);
  };
  const float wall = 640 - 150 * DecorationMotion::worldScale;
  expect(move(PointerInput::Phase::Down, 320, 10) &&
             move(PointerInput::Phase::Move, wall, 70) && motion.takeCollision() &&
             !motion.moving(),
         "touching the wall under a drag triggers contact without a throw");
  move(PointerInput::Phase::Move, wall + 20, 80);
  expect(!motion.takeCollision(), "dragging along the same wall does not retrigger");
  move(PointerInput::Phase::Up, wall + 20, 90);
  expect(motion.moving(), "a fast release starts the movement state");
  motion.update(.01);
  expect(motion.origin().x < wall && !motion.takeCollision(),
         "rebounding from an existing contact does not trigger a second hit");
  motion.update(1);
  expect(!motion.moving(), "dropping below the original threshold stops movement");

  const auto &catalog = app.state().library.decorations;
  const auto character = slotIndex(DecorationSlot::Character);
  const auto background = slotIndex(DecorationSlot::Background);
  const auto title = slotIndex(DecorationSlot::Title);
  expect(catalog[character].size() > 5 && catalog[background].size() >= 5,
         "built-in decoration manifests populate the picker");
  const auto &characterPath = app.state().settings.decorations.paths[character];
  expect(std::ranges::any_of(catalog[character], [&](const auto &entry) {
           return entry.descriptor.path() == characterPath &&
                  entry.name == "Little D" && !entry.thumbnail.empty();
         }), "the bundled default character is available");
  const auto anniversary = std::ranges::find_if(catalog[title], [](const auto &entry) {
    return entry.descriptor.path().ends_with("/_title_10th_anniversary/decoration.json");
  });
  expect(anniversary != catalog[title].end(), "the anniversary title is available");
  animation.load(*anniversary);
  expect(!animation.sprites().empty(), "the anniversary title starts on a visible frame");
  const auto *first = animation.quad(*animation.sprites().front().image);
  expect(first != nullptr, "the cropped frame has its prefab geometry");
  const float base = (*first)[1] + (*first)[5];
  const float top = (*first)[1];
  animation.update(1.5);
  expect(!animation.sprites().empty(), "the highlighted title frame is visible");
  const auto *highlighted = animation.quad(*animation.sprites().front().image);
  expect(highlighted && std::abs((*highlighted)[1] + (*highlighted)[5] - base) < .01f &&
             (*highlighted)[1] < top - 300,
         "the crown appears above the fixed base of the anniversary title");
  for (const auto &entries : catalog) {
    for (const auto &entry : entries) {
      try {
        animation.load(entry);
        animation.update(.25);
        animation.update(.25, true);
        animation.update(.25, true, true);
        animation.update(.25);
        expect(!animation.sprites().empty(), "the decoration has a preview pose");
      } catch (const std::exception &error) {
        throw std::runtime_error(entry.descriptor.uri() + ": " + error.what());
      }
    }
  }

  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.06);
  const auto avatarCenter = [] {
    const auto &lists = ImGui::GetDrawData()->CmdLists;
    expect(!lists.empty(), "the song selection has draw lists");
    const auto *list = lists.back();
    expect(list->_OwnerName && std::string_view(list->_OwnerName) == "##Foreground" &&
               list->VtxBuffer.Size >= 4,
           "song selection draws the character above the rest of the interface");
    const auto &a = list->VtxBuffer[0].pos;
    const auto &b = list->VtxBuffer[2].pos;
    return ImVec2{(a.x + b.x) / 2, (a.y + b.y) / 2};
  };
  const auto initial = avatarCenter();
  const auto songKey = app.state().settings.librarySelection.songKey;
  const auto dragTime = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, initial.x, initial.y, dragTime);
  finger(app, SDL_EVENT_FINGER_MOTION, initial.x - 90, initial.y + 70,
         dragTime + 45 * SDL_NS_PER_MS);
  app.runFor(0);
  const auto held = avatarCenter();
  expect(held.x < initial.x - 70 && held.y > initial.y + 50,
         "the character follows a touch drag on both axes");
  finger(app, SDL_EVENT_FINGER_UP, initial.x - 90, initial.y + 70,
         dragTime + 50 * SDL_NS_PER_MS);
  app.runFor(.15);
  const auto released = avatarCenter();
  expect(released.x < held.x - 20 && released.y > held.y + 15 &&
             app.state().settings.librarySelection.songKey == songKey,
         "the character keeps moving after release without changing songs");
  click(app, 1140, 44, true);
  expect(app.stage() == dnx::Stage::Decorations, "the library opens decorations");
  const auto previewAvatarCenter = []() {
    for (const auto *draw : ImGui::GetDrawData()->CmdLists) {
      for (const auto &command : draw->CmdBuffer) {
        const auto clip = command.ClipRect;
        if (command.ElemCount >= 6 && clip.x == 36 && clip.y == 104 &&
            clip.z == 620 && clip.w == 570) {
          const auto &a =
              draw->VtxBuffer[command.VtxOffset + draw->IdxBuffer[command.IdxOffset]].pos;
          const auto &b =
              draw->VtxBuffer[command.VtxOffset + draw->IdxBuffer[command.IdxOffset + 2]].pos;
          return ImVec2{(a.x + b.x) / 2, (a.y + b.y) / 2};
        }
      }
    }
    throw std::runtime_error("the character is clipped to the preview panel");
  };
  const auto previewInitial = previewAvatarCenter();
  const auto previewTime = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, previewInitial.x, previewInitial.y, previewTime);
  finger(app, SDL_EVENT_FINGER_MOTION, previewInitial.x + 162, previewInitial.y + 63,
         previewTime + 45 * SDL_NS_PER_MS);
  app.runFor(0);
  const auto previewHeld = previewAvatarCenter();
  expect(previewHeld.x > previewInitial.x + 140 &&
             previewHeld.y > previewInitial.y + 50,
         "the preview follows the same two-axis touch drag");
  finger(app, SDL_EVENT_FINGER_UP, previewInitial.x + 162, previewInitial.y + 63,
         previewTime + 50 * SDL_NS_PER_MS);
  app.runFor(.23);
  const auto previewReleased = previewAvatarCenter();
  expect(previewReleased.x > 36 && previewReleased.x < previewHeld.x - 20 &&
             previewReleased.y > previewHeld.y + 35 && previewReleased.y < 570,
         "the preview keeps moving and rebounds inside its own frame");
  ImGuiWindow *list = nullptr;
  for (auto *window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active && std::string_view(window->Name).contains("##decorationCatalog")) {
      list = window;
    }
  }
  expect(list && list->ScrollMax.y == 0, "each section initially fits one row");
  const float catalogWidth = list->ContentSize.x;
  click(app, 1196, 325, true);
  const auto chosen = app.state().settings.decorations.paths[background];
  expect(chosen == catalog[background][4].descriptor.path(),
         "tapping the sixth tile selects its background without expanding the section");
  expect(ViewerSettings::load(settingsFile).decorations.paths[background] == chosen,
         "the selected background persists in settings");
  click(app, 920, 123, true);
  expect(list->ScrollMax.y > 0, "expanding characters adds the remaining rows");
  expect(list->ScrollbarY && list->ContentSize.x == catalogWidth,
         "showing the catalog scrollbar preserves the grid width");
  const auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 1000, 590, now);
  app.runFor(.03);
  finger(app, SDL_EVENT_FINGER_MOTION, 1000, 410, now + 30 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 1000, 410, now + 40 * SDL_NS_PER_MS);
  app.runFor(.1);
  expect(list->Scroll.y > 60,
         "touch swipes move the original header offscreen");
  app.touchUi().cancel();
  click(app, 920, 123, true);
  expect(list->ScrollMax.y == 0 && list->ContentSize.x == catalogWidth,
         "the sticky header collapses the section without changing its width");
  click(app, 1220, 44, true);
  expect(app.stage() == dnx::Stage::SongSelect, "closing decorations returns to song selection");
  click(app, 1140, 44, true);
  expect(app.stage() == dnx::Stage::Decorations, "the library reopens decorations");
  app.runFor(0);
  expect(list->ScrollMax.y == 0 &&
             app.state().settings.decorations.paths[background] == chosen,
         "reopening collapses sections and keeps the chosen outfit");
  const auto gia = std::ranges::find(catalog[character], "Gia", &DecorationEntry::name);
  expect(gia != catalog[character].end() && gia->health.max == 25,
         "Gia has her original maximum health modifier");
  app.state().settings.decorations.paths[character] = gia->descriptor.path();
  app.state().settings.gameOptions.bleed = true;
  app.setStage(dnx::Stage::SongSelect);
  expect(app.loadChartAt(sampleSong(app), 0), "the Bleed sample chart loads");
  app.setStage(dnx::Stage::Gameplay);
  expect(app.judgments().health().maximum == 12500 &&
             app.judgments().health().fraction() == 1,
         "gameplay uses the selected character's health from the catalog");
  app.setStage(dnx::Stage::SongSelect);
  app.state().settings.gameOptions.characterHealth = false;
  app.state().settings.gameOptions.autoplay.mode = AutoMode::Off;
  app.setStage(dnx::Stage::Gameplay);
  expect(app.judgments().health().maximum == Health::baseMaximum &&
             app.judgments().health().fraction() == 1,
         "turning Character off starts Bleed with base health");
  app.seekBars(app.state().chart.lastNoteTime() + 1);
  expect(app.judgments().failed(), "Bleed remains active with Character off");
  app.shutdown();
  std::filesystem::remove(settingsFile);
}
