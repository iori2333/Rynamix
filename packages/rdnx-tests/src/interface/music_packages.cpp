#include "scenarios.h"
#include <algorithm>
#include <imgui.h>
#include <imgui_internal.h>
#include <print>
#include <string>

namespace {
std::string renderedText(dnx::App &app) {
  auto *context = ImGui::GetCurrentContext();
  ImGuiContextHook start{};
  start.Type = ImGuiContextHookType_NewFramePost;
  start.Callback = [](ImGuiContext *ctx, ImGuiContextHook *) {
    ImGui::LogToBuffer(0);
    // Keep the frame-wide capture until the caller has read it.
    ctx->LogWindow = nullptr;
  };
  const auto hook = ImGui::AddContextHook(context, &start);
  app.runFor(0);
  ImGui::RemoveContextHook(context, hook);
  std::string text(context->LogBuffer.c_str());
  ImGui::LogFinish();
  return text;
}
} // namespace

void runBgaFilter(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  auto &songs = app.state().library.songs;
  const auto fixture =
      std::ranges::find(songs, "_song_AnotherWorld", &SongEntry::id);
  expect(fixture != songs.end(), "the BGA filter fixture song exists");
  for (auto &chart : fixture->charts) {
    chart.media.bga.clear();
  }
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.08);
  click(app, 200, 120);
  click(app, 200, 345);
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
  app.setStage(dnx::Stage::SongSelect);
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
  click(app, 200, 214);
  expect(app.state().settings.librarySelection.filter == MusicFilter::BuiltIn,
         "the general built-in option selects all built-in packages");
  click(app, 200, 120);
  click(app, 200, 257);
  expect(app.state().settings.librarySelection.filter == MusicFilter::External,
         "the general external option selects all external packages");
  click(app, 200, 120);
  auto *popup = ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
  expect(popup && popup->ScrollMax.y > 0,
         "the grouped package picker can scroll to external packages");
  const auto center = popup->InnerRect.GetCenter();
  const auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, center.x, center.y + 120,
         now - 60 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, center.x, center.y - 120,
         now - 30 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, center.x, center.y - 120, now);
  app.runFor(.2);
  expect(popup->Scroll.y == popup->ScrollMax.y &&
             app.state().settings.librarySelection.filter ==
                 MusicFilter::External,
         "a swipe reaches the external packages without choosing an entry");
  // Two external packages are in the test fixture. Select the penultimate row.
  click(app, center.x, popup->InnerRect.Max.y - popup->WindowPadding.y - 63,
        true);
  expect(app.state().settings.librarySelection.filter == MusicFilter::Package &&
             app.state().settings.librarySelection.packageId == "external.one",
         "the external group selects one specific package");
  expect(app.loadSelectedChart(), "external package song loads");
  const auto &first = app.state().library.songs[app.state().currentSong];
  expect(first.name == "Package Beta",
         "equal orders sort by song ID in the current direction");
  expect(renderedText(app).contains("BPM  /  Test  /  External One"),
         "song metadata displays the actual package name beside the genre");
  app.setStage(dnx::Stage::SongSelect);
  click(app, 170, 66);
  ImGui::GetIO().AddInputCharactersUTF8("Alpha");
  app.runFor(.08);
  expect(app.loadSelectedChart() &&
             app.state().library.songs[app.state().currentSong].name ==
                 "Package Alpha",
         "search combines with a specific package filter");
  app.setStage(dnx::Stage::SongSelect);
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
  click(app, 200, 301);
  expect(app.state().settings.librarySelection.filter == MusicFilter::Singles,
         "the first filter group includes the singles option");
  expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
         "standalone ZIP preview plays through the shared audio loader");
  expect(app.loadSelectedChart(), "standalone chart and audio load");
  const auto &song = app.state().library.songs[app.state().currentSong];
  expect(!song.packageIndex && song.name == "Standalone Song" &&
             app.state().library.songKey(song) == "same-song-id",
         "standalone selection retains the unqualified song ID");
  expect(renderedText(app).contains("BPM  /  Test  /  单曲"),
         "standalone song metadata displays the localized single label");
  app.setStage(dnx::Stage::SongSelect);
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
