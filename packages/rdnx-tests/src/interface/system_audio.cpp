#include "scenarios.h"
#include "dnx/gameplay_ending.h"
#include <cmath>
#include <imgui.h>
#include <print>

void runSystemAudio(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.08);
  click(app, 170, 66);
  ImGui::GetIO().AddInputCharactersUTF8("no-matching-song-for-audio-test");
  app.runFor(.1);
  auto &audio = app.state().audio;
  expect(!app.loadSelectedChart() && audio.isPlaying() && audio.isLooping() &&
             std::abs(audio.duration() - 70.191) < .01,
         "an empty search loops the original no_event BGM");
  const double position = audio.position();
  ImGui::GetIO().AddInputCharactersUTF8("x");
  app.runFor(.12);
  expect(audio.position() > position,
         "editing an empty search does not restart no_event");
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_A, true);
  app.runFor(.04);
  ImGui::GetIO().AddKeyEvent(ImGuiKey_A, false);
  ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
  ImGui::GetIO().AddInputCharactersUTF8("Hemisphere");
  app.runFor(.1);
  expect(app.loadSelectedChart(), "matching a song restores the selection");
  app.setStage(dnx::Stage::SongSelect);
  expect(audio.isPlaying() && audio.isLooping() &&
             std::abs(audio.duration() - 70.191) > .01,
         "selecting a song replaces no_event with the song preview");
  auto &state = app.state();
  state.settings.gameOptions.bleed = true;
  state.settings.gameOptions.autoplay.mode = AutoMode::Off;
  expect(app.loadChartAt(sampleSong(app), 0), "failure sample loads");
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(10);
  state.playing = true;
  audio.play();
  app.runFor(.1);
  expect(audio.isPlaying() && audio.isFading() && audio.isFailureSoundPlaying(),
         "FAILED starts dead alongside the fading song");
  const double songPosition = audio.position();
  app.runFor(.2);
  expect(audio.isPlaying() && audio.position() > songPosition,
         "the dead sound does not replace or pause the song");
  app.runFor(GameplayEnding::failedDuration + .6);
  expect(app.stage() == dnx::Stage::Results && !audio.isLoaded() && audio.isFailureSoundPlaying(),
         "dead retains its tail on the silent failed result page");
  app.runFor(1.3);
  expect(!audio.isFailureSoundPlaying(), "dead plays once without looping");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("empty selection music and failure sound checks passed");
}
