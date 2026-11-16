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

void runNavigation(dnx::App &app, const std::filesystem::path &settingsFile) {
  app.setFrameMode(dnx::FrameMode::Fps60, false);
  app.runFor(.06);
  for (const auto point : std::array{SDL_Point{1196, 28}, SDL_Point{1244, 68},
                                     SDL_Point{1220, 44}}) {
    click(app, 700, 550);
    click(app, point.x, point.y, true);
    expect(app.stage() == 2, "settings touch target stays above the focused "
                             "song selection window");
    click(app, 1220, 44);
    expect(app.stage() == 0, "settings back button returns to the library");
  }
  auto *window = SDL_GetRenderWindow(app.state().render.handle());
  SDL_SetWindowSize(window, 640, 360);
  app.runFor(.1);
  click(app, 350, 275);
  click(app, 610, 22, true);
  expect(app.stage() == 2, "settings touch target scales with the window");
  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("navigation mouse and touch checks passed");
  return;
}
