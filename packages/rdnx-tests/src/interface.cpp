#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "interface/scenarios.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <imgui.h>
#include <print>
#include <stdexcept>
#include <string_view>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int sampleSong(dnx::App &app) {
  const auto &songs = app.state().library.songs;
  const auto sample =
      std::ranges::find(songs, "_song_hemisphere", &dnx::SongEntry::id);
  expect(sample != songs.end(),
         "Hemisphere exists in the built-in music package");
  return static_cast<int>(sample - songs.begin());
}
void click(dnx::App &app, float x, float y, bool touch, Uint8 button) {
  if (app.transitioning()) {
    app.runFor(dnx::SceneTransition::inDuration + .25);
  }
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  event.motion.which = touch ? SDL_TOUCH_MOUSEID : 0;
  event.motion.x = x;
  event.motion.y = y;
  SDL_PushEvent(&event);
  event = {};
  event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  event.button.which = touch ? SDL_TOUCH_MOUSEID : 0;
  event.button.button = button;
  event.button.x = x;
  event.button.y = y;
  event.button.down = true;
  SDL_PushEvent(&event);
  app.runFor(.12);
  event.type = SDL_EVENT_MOUSE_BUTTON_UP;
  event.button.down = false;
  SDL_PushEvent(&event);
  app.runFor(.45);
  if (app.transitioning()) {
    app.runFor(dnx::SceneTransition::inDuration + .25);
  }
}
int main(int argc, char **argv) try {
  const dnx::Note mixerNote{0, dnx::NoteType::Chain, 1.f, 2.f, 1.5f, -1};
  const float mixerCenter =
      dnx::noteStart(mixerNote, dnx::NoteSide::Left, 0) +
      dnx::noteWidth(mixerNote, dnx::NoteSide::Left, 0) / 2;
  expect(std::abs(dnx::mixerNoteCenter(mixerNote) - mixerCenter) < .001,
         "mixer effect anchor is the note center");
  expect(std::abs(dnx::mixerSliderStep(0, std::span(&mixerNote, 1), .9, .05) -
                  mixerCenter) < .001,
         "mixer slider and effects share the center anchor");
  dnx::Score run;
  expect(run.worstJudgment() == dnx::Judgment::Perfect,
         "initial run keeps the original pulse");
  run.perfect = 2;
  expect(run.worstJudgment() == dnx::Judgment::Perfect,
         "all Perfect keeps the original pulse");
  run.good = 1;
  ++run.perfect;
  expect(run.worstJudgment() == dnx::Judgment::Good,
         "Good persists through later Perfect judgments");
  run.miss = 1;
  ++run.perfect;
  expect(run.worstJudgment() == dnx::Judgment::Miss,
         "Miss disables the indicator for the rest of the run");
  dnx::Health health;
  for (int i = 0; i < 5; ++i) {
    health.apply(dnx::Judgment::Miss);
  }
  expect(std::abs(health.fraction() - .5f) < .001f,
         "Bleed health reports half fill after five misses");
  health.apply(dnx::Judgment::Perfect);
  health.apply(dnx::Judgment::Good);
  expect(health.current == 5030,
         "Bleed uses original Perfect and Good healing values");
  dnx::App app;
  const auto settingsFile =
      std::filesystem::temp_directory_path() /
      std::format("rynamix-interface-{}.json",
                  std::chrono::steady_clock::now().time_since_epoch().count());
  const bool packages = argc > 1 && std::string_view(argv[1]) == "--packages";
  const bool singles = argc > 1 && std::string_view(argv[1]) == "--singles";
  const auto externalDirectory =
      (packages || singles)
          ? std::optional(std::filesystem::path(DNX_MUSIC_FIXTURES) /
                          (singles ? "singles" : "external"))
          : std::nullopt;
  expect(app.init(dnx::ResourceId("packages/index.json"), settingsFile,
                  externalDirectory),
         "app initialization");
  if (argc > 1 && std::string_view(argv[1]) == "--system-audio") {
    runSystemAudio(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--tutorial") {
    runTutorial(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--bga-filter") {
    runBgaFilter(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--media") {
    runChartMedia(app, settingsFile);
    return 0;
  }
  if (packages) {
    runMusicPackages(app, settingsFile);
    return 0;
  }
  if (singles) {
    runStandaloneSongs(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--lifecycle") {
    runLifecycle(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--preferences") {
    runPreferences(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--display") {
    runDisplay(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--navigation") {
    runNavigation(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--sort") {
    runSorting(app, settingsFile);
    return 0;
  }
  if (argc > 1 && std::string_view(argv[1]) == "--pause") {
    runPause(app, settingsFile);
    return 0;
  }

  {
    dnx::ScenePresentation layer;
    auto &renderer = app.state().render;
    renderer.beginFrame({35, 65, 95, 255});
    layer.beginForeground(renderer);
    renderer.fillRect(0, 0, 1280, 720, {255, 255, 255, 255});
    layer.composeForeground(renderer, 0);
    const SDL_Rect area{640, 360, 1, 1};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(renderer.handle(), &area), SDL_DestroySurface);
    SDL_Color pixel;
    SDL_ReadSurfacePixel(surface.get(), 0, 0, &pixel.r, &pixel.g, &pixel.b,
                         &pixel.a);
    expect(pixel.r == 35 && pixel.g == 65 && pixel.b == 95,
           "transparent foreground retains the background instead of fading it "
           "to black");
  }
  {
    dnx::GameplayEnding ending;
    ending.load(app.state().render);
    for (auto kind :
         {dnx::EndingKind::AllPerfect, dnx::EndingKind::FullCombo}) {
      ending.begin(kind);
      expect(!ending.update(3.2, false),
             "success animation waits for music after the extended banner");
      expect(!ending.update(10, false),
             "music gate cannot be skipped by a completed banner");
      expect(ending.update(0, true),
             "finished music hands off to the common page transition");
    }
    ending.begin(dnx::EndingKind::Failed);
    expect(!ending.update(1.799, false),
           "FAILED keeps its extended display while the music plays");
    expect(ending.update(.002, false),
           "FAILED hands off without waiting for the song");
  }
  {
    auto &state = app.state();
    dnx::FieldRenderer field;
    field.load(state.render);
    dnx::Chart chart;
    auto pixel = [&](dnx::Judgment judgment, double now, int y = 600) {
      state.render.beginFrame(dnx::Color::rgb(0, 0, 0));
      field.draw(state.render, state.layout, chart, now, judgment);
      const SDL_Rect area{640, y, 1, 1};
      std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
          SDL_RenderReadPixels(state.render.handle(), &area),
          SDL_DestroySurface);
      expect(surface != nullptr, "field pulse readback");
      SDL_Color color;
      expect(SDL_ReadSurfacePixel(surface.get(), 0, 0, &color.r, &color.g,
                                  &color.b, &color.a),
             "field pulse pixel sampling");
      return color;
    };
    const auto perfect = pixel(dnx::Judgment::Perfect, 0);
    const auto good = pixel(dnx::Judgment::Good, 0);
    const auto dimGood = pixel(dnx::Judgment::Good, .5);
    const auto miss = pixel(dnx::Judgment::Miss, 0);
    const auto line = pixel(dnx::Judgment::Miss, 0, 627);
    expect(perfect.b > 0 && perfect.g > 0,
           "Perfect retains the original cyan glow");
    expect(good.g > 0 && good.r == 0 && good.b == 0, "Good glow is green");
    expect(good.g > dimGood.g, "Good glow retains the original pulse rhythm");
    expect(miss.r == 0 && miss.g == 0 && miss.b == 0,
           "Miss removes the pulse layer");
    expect(line.g > 0, "Miss leaves the judgment line visible");
  }
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  app.runFor(.05);
  expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
         "initial song selection starts looping preview audio");
  const double previewDuration = app.state().audio.duration();
  app.state().audio.seek(previewDuration / 2);
  click(app, 100, 242);
  expect(app.state().audio.isLooping() && app.state().audio.position() < 1,
         "changing selection switches to the new preview from its beginning");
  click(app, 100, 162);
  const double previewPosition = app.state().audio.position();
  click(app, 850, 379);
  expect(app.state().audio.position() > previewPosition,
         "selecting difficulty does not restart the preview");
  const float dpi = ImGui::GetStyle().FontScaleDpi;
  click(app, 760, 497);
  expect(app.state().settings.gameOptions.mirror,
         "mirror option accepts mouse input");
  click(app, 580, 497);
  expect(app.state().settings.gameOptions.bleed,
         "bleed option accepts mouse input");
  click(app, 1130, 497);
  expect(app.stage() == 0 && app.state().settings.gameOptions.autoplay.mode ==
                                 dnx::AutoMode::Test,
         "Auto tile selects development TEST mode");
  click(app, 1130, 497);
  expect(app.state().settings.gameOptions.autoplay.mode ==
             dnx::AutoMode::FullAuto,
         "Auto tile switches back to FULL AUTO");
  click(app, 1128, 642);
  expect(app.stage() == 1 && app.state().playing,
         "mouse starts selected chart");
  expect(!app.state().audio.isLooping() &&
             app.state().audio.duration() > previewDuration,
         "starting gameplay replaces the preview with non-looping full audio");
  click(app, 640, 400);
  expect(app.stage() == 1 && app.state().playing,
         "playfield mouse input keeps playback running");
  click(app, 640, 400, true);
  expect(app.stage() == 1 && app.state().playing,
         "playfield touch input keeps playback running");
  const auto &song = app.state().library.songs[app.state().currentSong];
  const auto original = dnx::loadChart(app.state().library.resolve(
      song, song.charts[app.state().currentChart].file));
  expect(std::abs(app.state().chart.notes.front().position -
                  (5 - original.notes.front().position -
                   original.notes.front().width)) < .001f,
         "mirror transforms center notes");
  click(app, 100, 30);
  expect(app.state().playing, "score display does not pause gameplay");
  click(app, 640, 48);
  expect(app.stage() == 1 && !app.state().playing,
         "HUD pauses without opening settings");
  const auto pausedPosition = app.state().audio.position();
  app.runFor(.05);
  expect(std::abs(app.state().audio.position() - pausedPosition) < .001,
         "HUD pause freezes audio");
  click(app, 640, 48, true);
  expect(app.stage() == 1 && app.state().playing,
         "HUD touch resumes without opening settings");
  expect(app.state().audio.position() >= pausedPosition,
         "HUD resume keeps audio position");
  app.openSettings();
  expect(app.stage() == 1, "settings cannot open during gameplay");
  SDL_Event key{};
  key.type = SDL_EVENT_KEY_DOWN;
  key.key.key = SDLK_F3;
  key.key.down = true;
  SDL_PushEvent(&key);
  app.runFor(.05);
  expect(app.stage() == 1 && app.state().playing,
         "F3 cannot open settings during gameplay");
  click(app, 640, 400, false, SDL_BUTTON_RIGHT);
  expect(app.stage() == 1 && app.state().playing,
         "right click cannot open settings during gameplay");
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  app.setStage(0);
  expect(app.state().audio.isPlaying() && app.state().audio.isLooping(),
         "returning to library restarts looping preview audio");
  float minAspect, maxAspect;
  SDL_GetWindowAspectRatio(window, &minAspect, &maxAspect);
  expect(std::abs(minAspect - 16.f / 9) < .001f &&
             std::abs(maxAspect - 16.f / 9) < .001f,
         "window is locked to landscape 16:9");
  SDL_SetWindowSize(window, 640, 480);
  app.runFor(.1);
  expect(std::abs(ImGui::GetStyle().FontScaleDpi - dpi) < .001f,
         "resize preserves device DPI");
  expect(std::abs(dnx::ui::safeSize.x / dnx::ui::safeSize.y - 16.f / 9) < .001f,
         "menu retains gameplay aspect ratio");
  click(app, 564, 321, true);
  expect(app.stage() == 1, "landscape play button accepts touch input");
  SDL_SetWindowSize(window, 960, 540);
  app.runFor(.1);
  expect(std::abs(ImGui::GetStyle().FontScaleDpi - dpi) < .001f,
         "landscape resize preserves device DPI");
  app.setStage(0);
  app.openSettings();
  app.state().settings.scrollSpeed = 1.75f;
  app.applySettings(false);
  app.runFor(.05);
  click(app, 915, 34);
  expect(app.stage() == 0, "settings return to library");
  expect(std::abs(dnx::ViewerSettings::load(settingsFile).scrollSpeed - 1.75f) <
             .001,
         "closing settings persists the global scroll speed");
  for (int songIndex : {0, sampleSong(app)}) {
    expect(app.loadChartAt(songIndex, 0), "global-speed sample chart loads");
    app.setStage(1);
    app.runFor(.05);
    expect(std::abs(app.state().settings.scrollSpeed - 1.75f) < .001,
           "changing songs preserves global scroll speed");
    app.setStage(0);
  }
  SDL_SetWindowSize(window, 1280, 720);
  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::Test;
  app.state().settings.gameOptions.autoplay.testWeights = {0, 1, 0};
  expect(app.loadChartAt(sampleSong(app), 0), "results sample chart loads");
  app.setStage(1);
  const double fullDuration = app.state().audio.duration();
  app.seekBars(app.state().chart.lastNoteTime() + app.state().windows.miss +
               .01);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.3);
  expect(app.stage() == 1 && !app.state().playing,
         "full combo enters an ending animation before results");
  expect(!app.state().audio.isLooping() &&
             std::abs(app.state().audio.duration() - fullDuration) < .001,
         "success animation keeps the song track until completion");
  expect(app.state().audio.isPlaying(),
         "success banner begins on the final judgment before the song ends");
  app.runFor(3.4);
  expect(app.stage() == 1 && app.state().audio.isPlaying(),
         "completed banner waits while the song continues");
  app.state().audio.seek(fullDuration - .08);
  app.runFor(1.2);
  expect(app.stage() == 3 && !app.state().playing,
         "success animation completes into results");
  const auto finalScore = app.results().score();
  expect(finalScore.total == 678 && finalScore.good == 678 &&
             finalScore.miss == 0,
         "result preserves complete TEST judgments including hold releases");
  expect(finalScore.value() == 632000 && finalScore.grade() == 'C',
         "result score and original C rank use the scoring rules");
  expect(app.state().audio.isLooping() && app.state().audio.isPlaying() &&
             app.state().audio.duration() < fullDuration,
         "results starts the looping original result BGM");
  app.runFor(.05);
  expect(app.results().score().value() == finalScore.value(),
         "result BGM does not advance the completed score");
  click(app, 900, 650, true);
  expect(app.stage() == 1 && app.state().playing &&
             !app.state().audio.isLooping(),
         "result retry touch starts full song from the beginning");
  expect(std::abs(app.state().audio.duration() - fullDuration) < .001 &&
             app.state().audio.position() < 1,
         "retry replaces result BGM with full song audio");
  app.seekBars(dnx::chartBars(fullDuration - .08, app.state().chart));
  app.runFor(4.2);
  expect(app.stage() == 3,
         "retry plays the success animation and finishes into results again");
  click(app, 1100, 650);
  expect(app.stage() == 0 && app.state().audio.isPlaying() &&
             app.state().audio.isLooping(),
         "result return button restores song preview");
  app.state().settings.gameOptions.bleed = true;
  app.state().settings.gameOptions.autoplay.testWeights = {0, 0, 1};
  expect(app.loadChartAt(sampleSong(app), 0), "Bleed failure sample loads");
  app.setStage(1);
  app.seekBars(5);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.1);
  expect(app.stage() == 1 && !app.state().playing,
         "lethal Bleed judgment starts the FAILED animation");
  const double failureBar = app.state().nowBars;
  const double failureAudio = app.state().audio.position();
  const auto frameMode = app.state().settings.frameMode;
  for (auto button : {SDLK_SPACE, SDLK_R, SDLK_ESCAPE, SDLK_UP, SDLK_DOWN,
                      SDLK_F2, SDLK_F3, SDLK_LEFTBRACKET, SDLK_RIGHTBRACKET}) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = button;
    event.key.down = true;
    SDL_PushEvent(&event);
  }
  app.runFor(.12);
  expect(app.stage() == 1 && !app.state().playing &&
             app.state().audio.isPlaying(),
         "failure animation locks pause, restart, seek, settings and return "
         "input");
  expect(app.state().nowBars > failureBar &&
             app.state().audio.position() > failureAudio,
         "notes and song audio continue during failure animation");
  expect(app.state().settings.frameMode == frameMode &&
             std::abs(app.state().audio.duration() - fullDuration) < .001,
         "input cannot change pacing or replace the song during the animation");
  click(app, 640, 48, true);
  expect(app.stage() == 1 && app.state().audio.isPlaying(),
         "HUD touch cannot pause the failure animation");
  app.runFor(2.7);
  expect(app.stage() == 3 && !app.state().playing && app.results().failed(),
         "failure animation completes directly into FAILED results");
  expect(app.results().score().miss == 10 &&
             app.results().score().total == 678 &&
             app.results().score().value() == 0,
         "failure settles the current score without judging the rest of the "
         "chart");
  expect(!app.state().audio.isPlaying() && !app.state().audio.isLoaded(),
         "FAILED results remain silent without loading result BGM");
  click(app, 900, 650, true);
  expect(app.stage() == 1 && app.state().playing &&
             app.state().audio.position() < 1,
         "retry starts a fresh run after failure");
  app.setStage(0);
  app.state().settings.gameOptions.bleed = false;
  expect(app.loadChartAt(sampleSong(app), 0), "ordinary clear sample loads");
  app.setStage(1);
  app.seekBars(dnx::chartBars(fullDuration - .08, app.state().chart));
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.3);
  app.runFor(.9);
  expect(
      app.stage() == 3 && !app.results().failed() &&
          app.results().score().miss == 678,
      "ordinary completion uses only a scene fade, without a status animation");
  for (auto shortcut : {SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8}) {
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = shortcut;
    key.key.down = true;
    key.key.mod = SDL_KMOD_SHIFT;
    SDL_PushEvent(&key);
    app.runFor(.05);
    expect(app.stage() == 3 && app.state().developmentResult,
           "Shift developer shortcut opens a marked result immediately");
    const auto &score = app.results().score();
    if (shortcut == SDLK_F5) {
      expect(score.perfect == score.total, "F5 previews All Perfect");
    }
    if (shortcut == SDLK_F6) {
      expect(score.good == 1 && score.miss == 0, "F6 previews Full Combo");
    }
    if (shortcut == SDLK_F7) {
      expect(score.miss == 1 && !app.results().failed(), "F7 previews Cleared");
    }
    if (shortcut == SDLK_F8) {
      expect(app.results().failed() && score.perfect == 5 && score.miss == 10,
             "F8 previews Failed with partial points");
    }
  }
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("interface checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "interface check failed: {}", error.what());
  return 1;
}
