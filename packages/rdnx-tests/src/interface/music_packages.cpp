#include "scenarios.h"
#include <algorithm>
#include <imgui.h>
#include <print>

namespace {
void key(dnx::App &app, SDL_Keycode code) {
  SDL_Event event{};
  event.type = SDL_EVENT_KEY_DOWN;
  event.key.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  event.key.key = code;
  event.key.down = true;
  SDL_PushEvent(&event);
  app.runFor(.04);
  event.type = SDL_EVENT_KEY_UP;
  event.key.down = false;
  SDL_PushEvent(&event);
  app.runFor(.04);
}
} // namespace
void runBgaFilter(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.08);
  click(app, 200, 120);
  for (int step = 0; step < 4; ++step) {
    key(app, SDLK_DOWN);
  }
  key(app, SDLK_RETURN);
  expect(app.state().settings.librarySelection.filter == MusicFilter::Bga,
         "the first filter group includes BGA after singles");
  click(app, 170, 66);
  ImGui::GetIO().AddInputCharactersUTF8("Another World");
  app.runFor(.08);
  expect(app.loadSelectedChart(), "an unconverted BGA is selectable");
  const auto &song = app.state().library.songs[app.state().currentSong];
  expect(song.id == "_song_AnotherWorld" && song.hasBga &&
             song.charts.front().media.bga.empty(),
         "BGA classification does not require a playable animation");
  app.setStage(0);
  click(app, 170, 66);
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_A, true);
  app.runFor(.04);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_A, false);
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
  ImGui::GetIO().AddInputCharactersUTF8("Hemisphere");
  app.runFor(.08);
  expect(!app.loadSelectedChart(),
         "the externally filtered static background is absent from BGA");
  app.shutdown();
  expect(ViewerSettings::load(settingsFile).librarySelection.filter ==
             MusicFilter::Bga,
         "the BGA category is saved on exit");
  std::filesystem::remove(settingsFile);
  std::println("BGA category and metadata-only filtering passed");
}

void runMusicPackages(dnx::App &app,
                      const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.08);
  click(app, 200, 120);
  expect(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId),
         "package control opens the grouped package popup");
  app.screenshot("music-package-menu.png", 1);
  key(app, SDLK_DOWN);
  key(app, SDLK_RETURN);
  expect(app.state().settings.librarySelection.filter == MusicFilter::BuiltIn,
         "the general built-in option selects all built-in packages");
  click(app, 200, 120);
  key(app, SDLK_DOWN);
  key(app, SDLK_RETURN);
  expect(app.state().settings.librarySelection.filter == MusicFilter::External,
         "the general external option selects all external packages");
  click(app, 200, 120);
  const auto builtin = std::ranges::count_if(app.state().library.packages,
                                             &MusicPackage::builtIn);
  for (int step = 0; step < builtin + 3; ++step) {
    key(app, SDLK_DOWN);
  }
  key(app, SDLK_RETURN);
  expect(app.state().settings.librarySelection.filter == MusicFilter::Package &&
             app.state().settings.librarySelection.packageId == "external.one",
         "the external group selects one specific package");
  expect(app.loadSelectedChart(), "external package song loads");
  const auto &first = app.state().library.songs[app.state().currentSong];
  expect(first.name == "Package Beta",
         "equal orders sort by song ID in the current direction");
  app.setStage(0);
  click(app, 170, 66);
  ImGui::GetIO().AddInputCharactersUTF8("Alpha");
  app.runFor(.08);
  expect(app.loadSelectedChart() &&
             app.state().library.songs[app.state().currentSong].name ==
                 "Package Alpha",
         "search combines with a specific package filter");
  app.setStage(0);
  const auto selected = app.state().settings.librarySelection;
  expect(selected.songKey == "external.one/same-song-id",
         "selection uses the package-qualified song key");
  app.shutdown();
  const auto saved = ViewerSettings::load(settingsFile);
  expect(saved.librarySelection == selected,
         "shutdown saves package, song and difficulty");
  App reopened;
  expect(reopened.init(ResourceId("packages/index.json"), settingsFile,
                       std::filesystem::path(DNX_MUSIC_FIXTURES) / "external"),
         "saved library reopens");
  expect(
      reopened.state().settings.librarySelection == selected &&
          reopened.loadSelectedChart() &&
          reopened.state().library.songs[reopened.state().currentSong].name ==
              "Package Alpha",
      "startup restores the selected group, package, song and difficulty");
  reopened.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("grouped package filter, combined search and selection "
               "persistence passed");
}

void runStandaloneSongs(dnx::App &app,
                        const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.08);
  click(app, 200, 120);
  key(app, SDLK_DOWN);
  key(app, SDLK_DOWN);
  key(app, SDLK_DOWN);
  key(app, SDLK_RETURN);
  expect(app.state().settings.librarySelection.filter == MusicFilter::Singles,
         "the first filter group includes the singles option");
  expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
         "standalone ZIP preview plays through the shared audio loader");
  expect(app.loadSelectedChart(), "standalone chart and audio load");
  const auto &song = app.state().library.songs[app.state().currentSong];
  expect(!song.packageIndex && song.name == "Standalone Song" &&
             app.state().library.songKey(song) == "same-song-id",
         "standalone selection retains the unqualified song ID");
  app.setStage(0);
  app.screenshot("standalone-songs.png");
  const auto selected = app.state().settings.librarySelection;
  app.shutdown();
  App reopened;
  expect(reopened.init(ResourceId("packages/index.json"), settingsFile,
                       std::filesystem::path(DNX_MUSIC_FIXTURES) / "singles"),
         "standalone selection reopens");
  expect(reopened.state().settings.librarySelection == selected &&
             reopened.loadSelectedChart() &&
             !reopened.state()
                  .library.songs[reopened.state().currentSong]
                  .packageIndex,
         "singles filter and raw song key persist across restarts");
  reopened.shutdown();
  std::filesystem::remove(settingsFile);
}
