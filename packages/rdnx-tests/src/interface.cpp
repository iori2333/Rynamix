#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "dnx/ui_widgets.h"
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
void waitForGameplayPlayback(dnx::App &app) {
  for (int i = 0; i < 14 && !app.state().playing; ++i) {
    app.runFor(.2);
  }
  expect(app.state().playing, "gameplay starts after the lead-in");
}

void finger(dnx::App &app, SDL_EventType type, float x, float y, Uint64 timestamp) {
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  int width = 0, height = 0;
  expect(SDL_GetWindowSize(window, &width, &height) && width > 0 && height > 0,
         "the window is available for finger input");
  SDL_Event event{};
  event.type = type;
  event.tfinger.timestamp = timestamp;
  event.tfinger.windowID = SDL_GetWindowID(window);
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = 2;
  event.tfinger.x = x / width;
  event.tfinger.y = y / height;
  SDL_PushEvent(&event);
}

int main(int argc, char **argv) try {
  const dnx::Note mixerNote{dnx::NoteId{0}, dnx::NoteType::Chain, 1.f, 2.f, 1.5f};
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
  for (int i = 0; i < 10; ++i) {
    health.apply(dnx::Judgment::Miss);
  }
  expect(std::abs(health.fraction() - .5f) < .001f,
         "Bleed health reports half fill after ten misses");
  health.apply(dnx::Judgment::Perfect);
  expect(health.current == 5020, "Bleed restores 20 health on Perfect");
  health.apply(dnx::Judgment::Good);
  expect(health.current == 5030, "Bleed restores 10 health on Good");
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
  if (argc > 1 && std::string_view(argv[1]) == "--localization") {
    runLocalization(app, settingsFile);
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
  if (argc > 1 && std::string_view(argv[1]) == "--decorations") {
    runDecorations(app, settingsFile);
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
    expect(!ending.update(dnx::GameplayEnding::failedDuration - .001, false),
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
  click(app, 850, 303);
  expect(app.state().audio.position() > previewPosition,
         "selecting difficulty does not restart the preview");
  const float dpi = ImGui::GetStyle().FontScaleDpi;
  click(app, 760, 421);
  expect(app.state().settings.gameOptions.mirror,
         "mirror option accepts mouse input");
  click(app, 760, 483);
  expect(app.state().settings.gameOptions.bleed,
         "bleed option accepts mouse input");
  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::Off;
  click(app, 1130, 421);
  expect(app.state().settings.gameOptions.accel,
         "Accel occupies the fourth tile on the first row");
  click(app, 1130, 421);
  expect(!app.state().settings.gameOptions.accel, "Accel toggles back off");
  click(app, 1130, 483);
  expect(app.state().settings.gameOptions.autoplay.mode ==
             dnx::AutoMode::FullAuto,
         "Auto tile selects FULL from OFF");
  click(app, 1130, 483);
  expect(app.state().settings.gameOptions.autoplay.mode ==
             dnx::AutoMode::LeftAuto,
         "Auto tile switches to L");
  click(app, 1130, 483);
  expect(app.state().settings.gameOptions.autoplay.mode ==
             dnx::AutoMode::RightAuto,
         "Auto tile switches to R");
  click(app, 1130, 483);
  expect(app.state().settings.gameOptions.autoplay.mode ==
             dnx::AutoMode::LeftRightAuto,
         "Auto tile switches to LR");
  click(app, 1130, 483);
  expect(app.state().settings.gameOptions.autoplay.mode == dnx::AutoMode::Off,
         "Auto tile returns to OFF");
  click(app, 1128, 642);
  for (int i = 0; i < 20 && app.transitioning(); ++i) {
    app.runFor(.1);
  }
  expect(app.stage() == dnx::Stage::Gameplay && !app.transitioning() && !app.state().playing &&
             !app.state().audio.isPlaying(),
         "mouse opens the gameplay screen before playback");
  app.runFor(.35);
  expect(!app.state().playing && !app.state().audio.isPlaying() &&
             app.state().nowBars == app.state().chart.timeOffset &&
             app.judgments().score().perfect == 0 &&
             app.judgments().score().good == 0 &&
             app.judgments().score().miss == 0,
         "the visible lead-in keeps audio and judgment at the start");
  waitForGameplayPlayback(app);
  expect(app.state().playing && app.state().audio.isPlaying(),
         "music starts automatically after the lead-in");
  expect(!app.state().audio.isLooping() &&
             app.state().audio.duration() > previewDuration,
         "starting gameplay replaces the preview with non-looping full audio");
  click(app, 640, 400);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().playing,
         "playfield mouse input keeps playback running");
  click(app, 640, 400, true);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().playing,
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
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing,
         "HUD pauses without opening settings");
  const auto pausedPosition = app.state().audio.position();
  app.runFor(.05);
  expect(std::abs(app.state().audio.position() - pausedPosition) < .001,
         "HUD pause freezes audio");
  click(app, 640, 48, true);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().playing,
         "HUD touch resumes without opening settings");
  expect(app.state().audio.position() >= pausedPosition,
         "HUD resume keeps audio position");
  app.openSettings();
  expect(app.stage() == dnx::Stage::Gameplay, "settings cannot open during gameplay");
  click(app, 640, 400, false, SDL_BUTTON_RIGHT);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().playing,
         "right click cannot open settings during gameplay");
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  app.setStage(dnx::Stage::SongSelect);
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
  expect(std::abs(dnx::ui::canvasSize.x / dnx::ui::canvasSize.y - 16.f / 9) < .001f,
         "menu retains gameplay aspect ratio");
  click(app, 564, 321, true);
  expect(app.stage() == dnx::Stage::Gameplay, "landscape play button accepts touch input");
  SDL_SetWindowSize(window, 960, 540);
  app.runFor(.1);
  expect(std::abs(ImGui::GetStyle().FontScaleDpi - dpi) < .001f,
         "landscape resize preserves device DPI");
  app.setStage(dnx::Stage::SongSelect);
  app.openSettings();
  app.state().settings.scrollSpeed = 1.75f;
  app.applySettings(false);
  app.runFor(.05);
  click(app, 915, 34);
  expect(app.stage() == dnx::Stage::SongSelect, "settings return to library");
  expect(std::abs(dnx::ViewerSettings::load(settingsFile).scrollSpeed - 1.75f) <
             .001,
         "closing settings persists the global scroll speed");
  for (int songIndex : {0, sampleSong(app)}) {
    expect(app.loadChartAt(songIndex, 0), "global-speed sample chart loads");
    app.setStage(dnx::Stage::Gameplay);
    app.runFor(.05);
    expect(std::abs(app.state().settings.scrollSpeed - 1.75f) < .001,
           "changing songs preserves global scroll speed");
    app.setStage(dnx::Stage::SongSelect);
  }
  SDL_SetWindowSize(window, 1280, 720);
  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::FullAuto;
  expect(app.loadChartAt(sampleSong(app), 0), "results sample chart loads");
  app.setStage(dnx::Stage::Gameplay);
  const double fullDuration = app.state().audio.duration();
  app.seekBars(app.state().chart.lastNoteTime() + app.state().windows.miss +
               .01);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.3);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing,
         "full combo enters an ending animation before results");
  expect(!app.state().audio.isLooping() &&
             std::abs(app.state().audio.duration() - fullDuration) < .001,
         "success animation keeps the song track until completion");
  expect(app.state().audio.isPlaying(),
         "success banner begins on the final judgment before the song ends");
  app.runFor(3.4);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().audio.isPlaying(),
         "completed banner waits while the song continues");
  app.state().audio.seek(fullDuration - .08);
  app.runFor(1.2);
  expect(app.stage() == dnx::Stage::Results && !app.state().playing,
         "success animation completes into results");
  const auto finalScore = app.results().score();
  expect(
      finalScore.total == 678 && finalScore.perfect == 678 &&
          finalScore.miss == 0,
      "result preserves complete FULL AUTO judgments including hold releases");
  expect(finalScore.value() == 1000000 && finalScore.grade() == dnx::Grade::O,
         "result score and original O rank use the scoring rules");
  expect(app.state().audio.isLooping() && app.state().audio.isPlaying() &&
             app.state().audio.duration() < fullDuration,
         "results starts the looping original result BGM");
  app.runFor(.05);
  expect(app.results().score().value() == finalScore.value(),
         "result BGM does not advance the completed score");
  const auto footerTop = dnx::ui::position(64, 600);
  const auto footerBottom = dnx::ui::position(460, 690);
  float autoBottom = footerTop.y;
  float bleedTop = footerBottom.y;
  for (const auto *list : ImGui::GetDrawData()->CmdLists) {
    for (const auto &vertex : list->VtxBuffer) {
      if (vertex.pos.x < footerTop.x || vertex.pos.x >= footerBottom.x ||
          vertex.pos.y < footerTop.y || vertex.pos.y >= footerBottom.y) {
        continue;
      }
      if (vertex.col == IM_COL32(255, 220, 145, 255)) {
        autoBottom = std::max(autoBottom, vertex.pos.y);
      } else if (vertex.col == dnx::ui::optionWarningAccent) {
        bleedTop = std::min(bleedTop, vertex.pos.y);
      }
    }
  }
  expect(autoBottom > footerTop.y && bleedTop < footerBottom.y &&
             autoBottom < bleedTop,
         "The gold auto mode sits above the red Bleed label in results");
  click(app, 900, 650, true);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing &&
             !app.state().audio.isPlaying() &&
             !app.state().audio.isLooping(),
         "result retry returns to the silent lead-in");
  waitForGameplayPlayback(app);
  expect(app.state().playing && app.state().audio.isPlaying(),
         "result retry starts the full song after the lead-in");
  expect(std::abs(app.state().audio.duration() - fullDuration) < .001 &&
             app.state().audio.position() < 1,
         "retry replaces result BGM with full song audio");
  app.seekBars(dnx::chartBars(fullDuration - .08, app.state().chart));
  app.runFor(4.2);
  expect(app.stage() == dnx::Stage::Results,
         "retry plays the success animation and finishes into results again");
  click(app, 1100, 650);
  expect(app.stage() == dnx::Stage::SongSelect && app.state().audio.isPlaying() &&
             app.state().audio.isLooping(),
         "result return button restores song preview");
  app.state().settings.gameOptions.bleed = true;
  app.state().settings.gameOptions.autoplay.mode = dnx::AutoMode::Off;
  expect(app.loadChartAt(sampleSong(app), 0), "Bleed failure sample loads");
  app.setStage(dnx::Stage::Gameplay);
  const int failureTotal = app.judgments().score().total;
  app.seekBars(10);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.1);
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing,
         "lethal Bleed judgment starts the FAILED animation");
  const double failureBar = app.state().nowBars;
  const double failureAudio = app.state().audio.position();
  expect(app.stage() == dnx::Stage::Gameplay && !app.state().playing &&
             app.state().audio.isPlaying(),
         "failure animation pauses gameplay while keeping the song playing");
  app.runFor(.15);
  expect(app.state().nowBars > failureBar &&
             app.state().audio.position() > failureAudio,
         "notes and song audio continue during failure animation");
  click(app, 640, 48, true);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().audio.isPlaying(),
         "HUD touch cannot pause the failure animation");
  app.runFor(2.7);
  expect(app.stage() == dnx::Stage::Results && !app.state().playing && app.results().failed(),
         "failure animation completes directly into FAILED results");
  expect(app.results().score().miss == 20 &&
             app.results().score().total == failureTotal &&
             app.results().score().value() == 0,
         "failure settles the current score without judging the rest of the "
         "chart");
  expect(!app.state().audio.isPlaying() && !app.state().audio.isLoaded(),
         "FAILED results remain silent without loading result BGM");
  click(app, 900, 650, true);
  waitForGameplayPlayback(app);
  expect(app.stage() == dnx::Stage::Gameplay && app.state().playing &&
             app.state().audio.position() < 1,
         "retry starts a fresh run after failure");
  app.setStage(dnx::Stage::SongSelect);
  app.state().settings.gameOptions.bleed = false;
  expect(app.loadChartAt(sampleSong(app), 0), "ordinary clear sample loads");
  app.setStage(dnx::Stage::Gameplay);
  app.seekBars(dnx::chartBars(fullDuration - .08, app.state().chart));
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.3);
  app.runFor(.9);
  expect(
      app.stage() == dnx::Stage::Results && !app.results().failed() &&
          app.results().score().miss == 678,
      "ordinary completion uses only a scene fade, without a status animation");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("interface checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "interface check failed: {}", error.what());
  return 1;
}
