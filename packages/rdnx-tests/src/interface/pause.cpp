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

void runPause(dnx::App &app, const std::filesystem::path &settingsFile) {
  expect(app.loadChartAt(sampleSong(app), 0), "pause sample loads");
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  app.setStage(1);
  app.state().playing = true;
  app.state().audio.play();
  app.runFor(.1);
  auto pixel = [&](int x, int y) {
    const SDL_Rect area{x, y, 1, 1};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(app.state().render.handle(), &area),
        SDL_DestroySurface);
    SDL_Color value;
    SDL_ReadSurfacePixel(surface.get(), 0, 0, &value.r, &value.g, &value.b,
                         &value.a);
    return value;
  };
  app.screenshot(
      (std::filesystem::temp_directory_path() / "rynamix-pause-playing.png")
          .string(),
      1);
  const auto bright = pixel(800, 690);
  click(app, 640, 48);
  expect(!app.state().playing, "pause button pauses playback");
  const double paused = app.state().audio.position();
  app.screenshot(
      (std::filesystem::temp_directory_path() / "rynamix-pause-paused.png")
          .string(),
      1);
  const auto dim = pixel(800, 690);
  expect(dim.r + dim.g + dim.b < bright.r + bright.g + bright.b,
         "pause dims the whole picture");
  click(app, 640, 400, true);
  expect(!app.state().playing &&
             std::abs(app.state().audio.position() - paused) < .001,
         "playfield touch cannot resume paused playback");
  click(app, 640, 48, true);
  expect(app.state().playing, "center button resumes playback");
  click(app, 640, 48);
  click(app, 732, 48, true);
  expect(app.stage() == 1 && !app.state().playing &&
             !app.state().audio.isPlaying(),
         "retry from pause shows the lead-in again");
  waitForGameplayPlayback(app);
  expect(app.stage() == 1 && app.state().playing &&
             app.state().audio.position() < 1,
         "right pause control restarts the chart with touch");
  click(app, 640, 48);
  click(app, 548, 48);
  expect(app.stage() == 0 && app.state().audio.isPlaying() &&
             app.state().audio.isLooping(),
         "left pause control returns to the selection preview");
  dnx::GameplayEnding ending;
  ending.load(app.state().render);
  for (auto kind : {dnx::EndingKind::AllPerfect, dnx::EndingKind::FullCombo}) {
    ending.begin(kind);
    expect(!ending.update(dnx::GameplayEnding::successDuration + .1, false),
           "completed banner waits for the original song");
    app.state().render.beginFrame({25, 45, 65, 255});
    ending.draw(app.state().render);
    for (auto point : std::array{SDL_Point{400, 360}, SDL_Point{640, 360},
                                 SDL_Point{900, 360}, SDL_Point{640, 310}}) {
      const auto color = pixel(point.x, point.y);
      expect(color.r == 25 && color.g == 45 && color.b == 65,
             "finished FC/AP animation leaves no mesh, glow or dark-mask "
             "residue");
    }
  }
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::filesystem::remove(std::filesystem::temp_directory_path() /
                          "rynamix-pause-playing.png");
  std::filesystem::remove(std::filesystem::temp_directory_path() /
                          "rynamix-pause-paused.png");
  std::println("pause controls, dimming and clean ending checks passed");
  return;
}
