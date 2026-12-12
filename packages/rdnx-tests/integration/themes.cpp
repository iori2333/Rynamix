#include "dnx/app.h"
#include "dnx/decoration_animation.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/json.h"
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
  const auto zipped = readAnimationJson(
      state.themes.selected("archive").file("animations.flash.normal"));
  expect(zipped.at("tracks").at("scaleX") == .75 &&
             zipped.at("tracks").at("opacity") == .5,
         "ZIP themes resolve sibling bases and override a single field");
  const auto gradeA = readAnimationJson(builtin.file("animations.grade.A"));
  expect(gradeA.at("textures").at("particle") == "textures/light.png" &&
             gradeA.at("textures").at("badge") == "textures/A.png",
         "a grade owns its badge and inherits the particle texture");
  DecorationAnimation anim;
  anim.load(
      DecorationEntry{ResourceId("themes/folder/sprite.json"), {}, "Test", {}});
  const auto spriteIs = [&](std::string_view path) {
    return anim.sprites().size() == 1 &&
           anim.sprites().front().image->path() == path;
  };
  expect(spriteIs("themes/folder/art/west.png"), "sprite starts at frame zero");
  anim.update(.25);
  expect(spriteIs("themes/folder/art/east.png"), "sprite switches on the key");
  anim.update(.75);
  expect(spriteIs("themes/folder/art/west.png"), "sprite loops at duration");
  expect(state.theme().file("notes.tap.normal.left").path() ==
                 "themes/folder/art/west.png" &&
             state.theme().file("notes.tap.normal.body").path() ==
                 "themes/folder/art/middle.png" &&
             state.theme().file("notes.tap.normal.right").path() ==
                 "themes/folder/art/east.png",
         "field names assign parts independently of JSON order");
  expect(state.themes.selected("invalid").file("layout.slider") ==
             builtin.file("layout.slider"),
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
    const auto pixels = [&]() {
      ImageSurface image(SDL_RenderReadPixels(state.render.handle(), nullptr));
      expect(image != nullptr, "read gameplay frame");
      const auto *first = static_cast<const Uint8 *>(image->pixels);
      return std::vector<Uint8>(first, first + image->h * image->pitch);
    };
    const auto frame = [&](std::string id) {
      state.settings.gameplayTheme = std::move(id);
      stage.enter(state);
      state.render.beginFrame(Color::rgb(10, 20, 30));
      ImGui::NewFrame();
      stage.draw(state, 0);
      ImGui::EndFrame();
      return pixels();
    };
    const auto original = frame("default");
    expect(frame("unlisted") == original,
           "undeclared conventional paths have no effect");
    expect(frame("invalid") == original,
           "invalid animations use the built-in data");
    expect(frame("visual") == original,
           "a theme cannot change the global beat glow");
    for (const auto key : {"animations.background", "animations.layout",
                           "animations.sideCue", "background.video"}) {
      expect(!builtin.defaults->contains(key) &&
                 !state.theme().overrides.contains(key),
             "global HUD settings are excluded from theme resources");
    }
    expect(state.theme().file("animations.flash.normal").path() ==
               "themes/visual/motion/light.json",
           "hit flash animation remains themeable");
    for (const auto key : {"grade.O", "grade.texture.light", "effects.perfect",
                           "ending.texture.splash", "ending.vertices"})
      expect(!builtin.defaults->contains(key) &&
                 !state.theme().overrides.contains(key),
             "standalone animation textures and buffers are not theme slots");
    const auto inherited =
        readAnimationJson(state.theme().file("animations.ending.fc"));
    expect(inherited.at("textures").at("splash") == "base/splash.png",
           "inherited texture paths are relative to the declaring file");
    const auto &title = inherited.at("layers").at("title");
    expect(!inherited.contains("_base") &&
               inherited.at("tracks").at("shade") == .25 &&
               inherited.at("tracks").at("opacity") == 1 &&
               title.at("size").at(0) == 75 &&
               !title.at("tracks").contains("x") &&
               title.at("tracks").at("scaleY") == 1,
           "inherit nested objects across folders, replace arrays and delete "
           "with null");
    for (const auto path :
         {"themes/invalid/cycle.json", "themes/invalid/missing.json",
          "themes/visual/motion/outside.json"}) {
      bool rejected = false;
      try {
        readAnimationJson(ResourceId(path));
      } catch (const std::invalid_argument &) {
        rejected = true;
      }
      expect(rejected, "reject cycles, missing bases and directory traversal");
    }
    HitEffects effects;
    effects.load(state.render, state.theme());
    const std::array judgments{NoteJudgment{Judgment::Perfect, .1}};
    const auto effect = [&](HitEffectLayer layer, double age) {
      state.render.beginFrame(Color::rgb(10, 20, 30));
      effects.draw(state.render, state.chart.notes, NoteSide::Center,
                   RegionType::None, state.layout, .1 + age, 1, 1, judgments,
                   layer);
      return pixels();
    };
    const auto clear = effect(HitEffectLayer::Flash, 1);
    expect(effect(HitEffectLayer::Flash, .02) != clear &&
               effect(HitEffectLayer::Flash, .1) == clear,
           "the themed flash follows its declared duration");
    expect(effect(HitEffectLayer::Particles, .1) != clear,
           "shortening the flash leaves the particle lifetime intact");
    GameplayEnding ending;
    ending.load(state.render, state.theme());
    ending.begin(EndingKind::Failed);
    expect(!ending.update(.25, false) && ending.update(.25, false),
           "failure ends on its own animation boundary");
    ending.begin(EndingKind::FullCombo);
    expect(!ending.update(.75) && !ending.update(.25, false) &&
               ending.update(0),
           "success restarts its clock and still waits for the music");
    const auto renderEnding = [&](EndingKind kind, double elapsed) {
      ending.begin(kind);
      ending.update(elapsed);
      state.render.beginFrame(Color::rgb(10, 20, 30));
      ending.draw(state.render);
      return pixels();
    };
    expect(renderEnding(EndingKind::FullCombo, 1) == clear,
           "no residual ending layer at the end of a clip");
    const auto inheritedAP = renderEnding(EndingKind::AllPerfect, 1.2);
    const auto customEnding = renderEnding(EndingKind::FullCombo, .5);
    ending.load(state.render, builtin);
    const auto ap = renderEnding(EndingKind::AllPerfect, 1.2);
    expect(ap == inheritedAP, "FC and failure overrides leave AP unchanged");
    const auto fc = renderEnding(EndingKind::FullCombo, 1.2);
    const auto failed = renderEnding(EndingKind::Failed, .9);
    expect(ap != fc && fc != customEnding && failed != fc && failed != clear,
           "success titles, failure and custom sprites draw distinct frames");
    expect(renderEnding(EndingKind::AllPerfect, .42) != ap &&
               renderEnding(EndingKind::Failed, .45) != failed,
           "mesh and sprite layers change over time");
    ending.load(state.render, state.themes.selected("invalid"));
    expect(renderEnding(EndingKind::AllPerfect, 1.2) == ap,
           "broken ending definitions fall back to the built-in scene");
    ending.load(state.render, state.themes.selected("corrupt"));
    expect(renderEnding(EndingKind::FullCombo, 1.2) == fc,
           "truncated vertex data falls back to the built-in geometry");
    expect(renderEnding(EndingKind::Failed, .9) == failed,
           "a broken texture falls back with the whole animation including "
           "timing");
    expect(renderEnding(EndingKind::Cleared, 0) == clear &&
               !ending.update(0, false) && ending.update(0, true),
           "ordinary clears have no overlay and still wait for music");
    GradeBadge badge;
    for (auto grade : {Grade::O, Grade::Y, Grade::X, Grade::S, Grade::A,
                       Grade::B, Grade::C, Grade::D, Grade::E, Grade::F}) {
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
