#include "dnx/app.h"
#include "dnx/stage_gameplay.h"
#include "fixtures.h"
#include <imgui.h>

int testMain(int, char **) {
  using namespace dnx;
  test::TempDirectory profile;
  const auto settings = profile.path / "settings.json";
  ViewerSettings preferences;
  preferences.gameplayTheme = "folder";
  preferences.save(settings);
  App app;
  expect(app.init(ResourceId("packages/index.json"), settings,
                  profile.path / "music", StartupMode::Direct,
                  std::filesystem::path(DNX_THEME_FIXTURES)),
         "app loads isolated themes");
  auto &state = app.state();
  expect(
      state.settings.gameplayTheme == "folder" &&
          state.themes.entries.size() == 8,
      "saved theme restored, invalid manifests skipped, directories win ties");
  const auto &builtin = state.themes.entries.front();
  expect(builtin.id == "default" && builtin.name == "Default" &&
             &state.themes.selected("") == &builtin,
         "the built-in package is loaded from its manifest and owns the "
         "default ID");
  app.runFor(0);
  expect(state.theme().file("notes.tap").path() == "themes/folder/art/west.png",
         "the manifest maps semantic keys to arbitrary package paths");
  expect(state.themes.selected("invalid").file("field.slider") ==
             builtin.file("field.slider"),
         "external resource paths stay inside the theme");
  for (const auto id : {"invalid", "default", "folder"}) {
    state.settings.gameplayTheme = id;
    app.runFor(0);
  }
  state.chart = {};
  state.chart.barPerMin = 30;
  state.chart.songName = "Theme";
  state.chart.difficulty = "NORMAL";
  state.chart.notes.push_back({NoteId{1}, NoteType::Tap, .1f, 2.f, 1.f});
  state.chartLoaded = true;
  {
    GameplayStage stage;
    const auto frame = [&](std::string id) {
      state.settings.gameplayTheme = std::move(id);
      stage.enter(state);
      state.render.beginFrame(Color::rgb(10, 20, 30));
      ImGui::NewFrame();
      stage.draw(state, 0);
      ImGui::EndFrame();
      ImageSurface pixels(SDL_RenderReadPixels(state.render.handle(), nullptr));
      expect(pixels != nullptr, "read gameplay frame");
      const auto *first = static_cast<const Uint8 *>(pixels->pixels);
      return std::vector<Uint8>(first, first + pixels->h * pixels->pitch);
    };
    const auto original = frame("default");
    expect(frame("") == original, "legacy empty selection uses default");
    expect(frame("unlisted") == original,
           "undeclared conventional paths have no effect");
    expect(frame("invalid") == original,
           "invalid animations use the built-in data");
    expect(frame("visual") == original,
           "a theme cannot change the global beat glow");
    for (const auto key : {"animation.background", "animation.layout",
                           "animation.sideCue"}) {
      expect(!builtin.defaults->contains(key) &&
                 !state.theme().overrides.contains(key),
             "global HUD settings are excluded from theme resources");
    }
    expect(state.theme().file("animation.flash").path() ==
               "themes/visual/motion/light.json",
           "hit flash animation remains themeable");
    expect(state.theme().file("ending.ap.image").path() ==
                   "themes/visual/custom/splash.png" &&
               state.theme().file("ending.ap.video") ==
                   builtin.file("ending.ap.video"),
           "ending image and video are independent manifest keys");
    GradeBadge badge;
    for (auto grade : {Grade::O, Grade::A, Grade::F}) {
      badge.load(state.render, state.theme(), grade);
      badge.load(state.render, builtin, grade);
    }
    const auto custom = frame("folder");
    expect(custom != original, "directory overrides Tap textures");
    expect(frame("archive") == custom, "ZIP renders the same Tap");
    expect(frame("partial") == original, "missing parts revert the full strip");
    expect(frame("corrupt") == original, "bad PNG reverts the full strip");
    expect(frame("missing") == original, "unknown ID uses built-in HUD");
    expect(frame("archive") == custom && frame("default") == original,
           "repeated theme switches restore the expected frame");
  }
  app.shutdown();
  return 0;
}
