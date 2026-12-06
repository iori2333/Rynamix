#include "scenarios.h"
#include <algorithm>
#include <print>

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
  std::println("navigation mouse and touch checks passed");
  return;
}

void runDecorations(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  const auto &catalog = app.state().library.decorations;
  const auto background = slotIndex(DecorationSlot::Background);
  expect(!catalog[background].empty(), "the packaged background catalog loads");
  app.setFrameMode(FrameMode::Fps60, false);
  app.runFor(.1);
  click(app, 1140, 44, true);
  expect(app.stage() == Stage::Decorations, "the library opens decorations");
  const auto previous = app.state().settings.decorations.paths[background];
  click(app, 1196, 325, true);
  const auto chosen = app.state().settings.decorations.paths[background];
  expect(chosen != previous &&
             std::ranges::any_of(catalog[background],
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
}
