#include "app.h"
#include "dnx/decoration_animation.h"
#include "dnx/game/playfield_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/json.h"
#include "dnx/platform.h"
#include "dnx/playfield_assets.h"
#include "dnx/render/sdl3.h"
#include "dnx/stage_gameplay.h"
#include "dnx/tests/fixtures.h"
#include "dnx/ui_assets.h"
#include "dnx/ui_text.h"
#include "dnx/ui_widgets.h"
#include <algorithm>
#include <imgui.h>

namespace {
SDL_Renderer *native(const dnx::Renderer &renderer) {
  return dnx::render::sdl3::renderer(renderer.device());
}

struct DestroySurface {
  void operator()(SDL_Surface *image) const { SDL_DestroySurface(image); }
};
using ImageSurface = std::unique_ptr<SDL_Surface, DestroySurface>;
int samplePixel(const ImageSurface &image, float x, float y) {
  Uint8 r, g, b, a;
  expect(image != nullptr, "read rendered frame");
  expect(SDL_ReadSurfacePixel(
             image.get(), int(x * image->w / dnx::canvas::width),
             int(y * image->h / dnx::canvas::height), &r, &g, &b, &a),
         "sample gameplay pixel");
  return (r << 16) | (g << 8) | b;
}

void checkThemeMedia(dnx::App &app) {
  using namespace dnx;
  auto &state = app.state();
  const auto &builtin = state.themes.entries.front();
  const auto &invalid = state.themes.selected("invalid");
  expect(invalid.file("icons.back") == builtin.file("icons.back"),
         "theme icons cannot escape the package");
  const auto rankPixel = [&] {
    auto &cache = *static_cast<ui::IconCache *>(ImGui::GetIO().UserData);
    const auto &icon = cache.get(ui::Icon::Rank, 24);
    expect(&icon == &cache.get(ui::Icon::Rank, 32),
           "icon sizes in the same raster bucket reuse one texture");
    state.render.beginFrame(Color::rgb(0, 0, 0));
    state.render.drawTexture(icon, 0, 0, 128, 128);
    return samplePixel(
        ImageSurface(SDL_RenderReadPixels(native(state.render), nullptr)), 64,
        64);
  };
  state.settings.gameplayTheme = "archive";
  app.runFor(0);
  expect(rankPixel() == 0xff0000,
         "rank uses the SVG declared in the ZIP theme");
  expect(state.theme().image(state.render, "startup.logo").w == 60,
         "startup uses the logo declared in the ZIP theme");
  state.audio.loadMusic(state.theme(), "audio.music.result");
  near(state.audio.duration(), .5, .01, "result music uses the ZIP override");
  state.audio.play(true);
  state.audio.playFailureSound();
  expect(state.audio.isFailureSoundPlaying(), "theme failure sample starts");
  state.settings.gameplayTheme = "invalid";
  app.runFor(0);
  expect(!state.audio.isFailureSoundPlaying() && state.audio.isPlaying() &&
             state.audio.isLooping(),
         "theme switch releases old effects and keeps current music");
  near(state.audio.duration(), .5, .01,
       "theme switch does not replace current music");
  expect(rankPixel() == 0xffffff &&
             invalid.image(state.render, "startup.logo").w == 16,
         "invalid SVG and PNG fall back independently after a cache reset");
  state.audio.loadMusic(invalid, "audio.music.result");
  near(state.audio.duration(), 3, .01,
       "invalid theme music falls back after decode");
  state.audio.playFailureSound();
  expect(state.audio.isFailureSoundPlaying(),
         "missing theme effect uses the default clip");
  state.audio.stop();
  state.settings.gameplayTheme = "folder";
  app.runFor(0);
}

void checkField(dnx::AppState &state) {
  using namespace dnx;
  const auto &theme = state.themes.selected("effects");
  const auto &builtin = state.themes.selected("default");
  const auto slider = [&](const Theme &source) {
    return source.group<2>(state.render, "layout.slider", {"body", "frame"});
  };
  const auto fallback = slider(state.themes.selected("corrupt"));
  const auto original = slider(builtin);
  expect(fallback[0].w == original[0].w && fallback[1].h == original[1].h,
         "inconsistent slider canvases revert both layers");
  game::FieldRenderer field;
  PlayfieldAssets assets;
  const auto &fieldVisuals = assets.visuals().field;
  const float x = game::field::sideX;
  const float floorY = game::field::pianoY;
  assets.loadField(state.render, state.themes.selected("invalid"));
  expect(fieldVisuals.edges.pianoTop == floorY - 3.5f &&
             fieldVisuals.edges.sideInnerX == x - 2.5f,
         "a malformed glow also restores the default core");
  Chart chart;
  chart.leftRegion = chart.rightRegion = RegionType::Mixer;
  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.draw(state.render.canvas(), fieldVisuals, chart, 0, Judgment::Miss);
  ImageSurface image(SDL_RenderReadPixels(native(state.render), nullptr));
  for (int offset = -7; offset <= 7; ++offset) {
    expect(samplePixel(image, 960, floorY + offset) &&
               samplePixel(image, x + offset, 540) &&
               samplePixel(image, canvas::mirrorX(x) + offset, 540),
           "no exposed background between the default line cores and glows");
  }

  // Scan across both joins between the piano caps and its middle.
  for (float xPos = 4; xPos <= 1916; xPos += .5f)
    expect(samplePixel(image, xPos, floorY) != 0, "continuous piano strip");

  assets = {};
  assets.loadField(state.render, theme);
  const auto edges = fieldVisuals.edges;
  expect(edges.sideInnerX == x - 8 && edges.pianoTop == floorY - 12,
         "only the core strip determines judgment line edges");
  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.draw(state.render.canvas(), fieldVisuals, chart, 0, Judgment::Miss);
  image.reset(SDL_RenderReadPixels(native(state.render), nullptr));
  const int blended = samplePixel(image, 960, floorY);
  expect((blended >> 16) > ((blended >> 8) & 255) && (blended & 0xff00) != 0,
         "the red core is layered over the green glow");
  expect(samplePixel(image, 12, floorY) == 0xff00ff &&
             samplePixel(image, 32, floorY) == blended &&
             samplePixel(image, 1888, floorY) == 0x00ffff &&
             samplePixel(image, 1860, floorY) == blended,
         "precomposed strip preserves asymmetric end caps");

  expect(fieldVisuals.sliderBody.valid() && fieldVisuals.sliderFrame.valid() &&
             fieldVisuals.sideLine.w == edges.pianoTop,
         "field loader assembles the slider and trims side lines to the piano "
         "core");
}

void checkProgress(dnx::AppState &state) {
  using namespace dnx;
  UiAssets assets;
  HudPresenter hud;
  const auto saved = state.session.nowBars();
  const double length =
      state.audio.isLoaded()
          ? chartBars(state.audio.duration(), state.session.chart())
          : state.session.chart().lastNoteTime();
  const auto draw = [&](double fraction) {
    state.session.seek(fraction * length);
    state.render.beginFrame(Color::rgb(0, 0, 0));
    auto view = hudView(state);
    view.mode = ui::HudMode::ReadOnly;
    hud.draw(state.render, view, 0);
    return ImageSurface(SDL_RenderReadPixels(native(state.render), nullptr));
  };
  const auto load = [&](const char *id) {
    const auto &theme = state.themes.selected(id);
    assets.load(state.render, theme);
    hud.load(state.render, theme, assets);
    hud.enter(state);
  };
  load("effects");
  const auto middle = draw(.5);
  for (int x = 880; x < 926; ++x)
    expect(samplePixel(middle, x, 8) == 0xff0000,
           "core body continues inside the wider glow head");
  expect(samplePixel(middle, 840, 8) == 0xff0000 &&
             samplePixel(middle, 840, 32) == 0xff,
         "progress core covers only the top of its glow");
  expect(samplePixel(middle, 912, 8) == 0xff0000 &&
             samplePixel(middle, 912, 32) == 0xffff00 &&
             samplePixel(middle, 978, 8) == 0xff00 &&
             samplePixel(middle, 1008, 32) == 0xffff00,
         "progress heads of different widths center on the same time");
  expect(samplePixel(draw(0), 10, 8) == 0xff00 &&
             samplePixel(draw(1), 1910, 8) == 0xff00,
         "progress heads stay visible at both ends");
  load("invalid");
  const auto fallback = draw(.5);
  load("default");
  const auto original = draw(.5);
  for (int y = 1; y <= 12; ++y)
    expect(samplePixel(original, 840, y) != 0,
           "the default progress glow meets the core");
  expect(samplePixel(fallback, 840, 2) == samplePixel(original, 840, 2),
         "mismatched glow heights revert both progress layers");
  state.session.seek(saved);
}

void checkTextStyles(dnx::AppState &state) {
  using namespace dnx::ui;
  state.render.beginFrame(dnx::Color::rgb(0, 0, 0));
  ImGui::NewFrame();
  constexpr TextStyle title{type::display};
  constexpr TextStyle score{type::score, ink::primary, TextStyle::Face::Title};
  const auto name = std::string(60, 'W') + " 長い曲名";
  const auto fitted = title.fit(name, 1290);
  expect(fitted.size < title.size && title.fit("A", 1290).size == title.size &&
             fitted.color == title.color && fitted.font() == title.font(),
         "title fitting only shrinks oversized names");
  expect(score.font() == titleFont && score.bounds("10000000").width() < 837,
         "the score preset fits an eight-digit rank result");
  auto &draw = *ImGui::GetForegroundDrawList();
  fitted.draw(draw, 108, 174, name);
  const float edge = position(108 + 1290, 174).x;
  expect(!draw.VtxBuffer.empty() &&
             std::ranges::all_of(draw.VtxBuffer,
                                 [&](const ImDrawVert &v) {
                                   return v.pos.x <= edge + unit(2);
                                 }),
         "a fitted mixed-script title stays within the result title column");
  ImGui::EndFrame();
}

void checkHudColors(dnx::AppState &state) {
  using namespace dnx;
  const auto &invalid = state.themes.selected("invalid").hudColors;
  expect(invalid.title.r == 239 && invalid.icon.g == 247 &&
             invalid.score.r == 171 && invalid.score.a == 0 &&
             invalid.combo.a == 255,
         "bad and missing HUD colors fall back independently");
  const auto savedBleed = state.settings.gameOptions.bleed;
  const auto savedTutorial = state.tutorial;
  state.settings.gameOptions.bleed = true;
  UiAssets assets;
  HudPresenter hud;
  const auto &theme = state.themes.selected("archive");
  assets.load(state.render, theme);
  hud.load(state.render, theme, assets);
  const auto draw = [&](bool paused) {
    hud.enter(state);
    auto view = hudView(state);
    view.combo = 123;
    view.mode = paused ? ui::HudMode::Paused : ui::HudMode::Playing;
    state.render.beginFrame(Color::rgb(0, 0, 0));
    hud.draw(state.render, view, .11f);
    return ImageSurface(SDL_RenderReadPixels(native(state.render), nullptr));
  };
  const auto has = [](const ImageSurface &image, int left, int top, int right,
                      int bottom, int color) {
    for (int y = top; y < bottom; ++y)
      for (int x = left; x < right; ++x)
        if (samplePixel(image, float(x), float(y)) == color)
          return true;
    return false;
  };
  const auto themed = draw(false);
  expect(has(themed, 110, 15, 390, 140, 0x111213) &&
             has(themed, 1490, 15, 1810, 140, 0x212223),
         "themed score and combo appear at the playfield edges");
  expect(has(themed, 36, 940, 1400, 1030, 0x313233) &&
             has(themed, 36, 1000, 400, 1080, 0x63b8ff),
         "theme title and global difficulty colors reach the rendered footer");
  expect(samplePixel(themed, 500, 55) != 0 &&
             samplePixel(themed, 500, 155) == 0,
         "the HUD gradient ends above the field");
  const auto paused = draw(true);
  const auto shade = samplePixel(paused, 500, 500);
  expect((shade >> 16) >= 30 && (shade >> 16) <= 33,
         "half pause fade multiplies the theme overlay alpha");
  state.tutorial.emplace(
      nlohmann::json::parse(R"([{"bar":0,"text":{"en":"Demo"}}])"),
      Language::English);
  expect(!hudView(state).health && hudView(state).hint == "Demo" &&
             has(draw(false), 36, 1000, 400, 1080, 0x414243),
         "tutorial hint replaces difficulty with the theme subtitle color and "
         "suppresses health");
  state.settings.gameOptions.bleed = savedBleed;
  state.tutorial = savedTutorial;
}

void checkGradeStyles(dnx::AppState &state) {
  using namespace dnx;
  GradeBadge badge;
  auto &renderer = state.render;
  const auto draw = [&](Grade grade, float size) {
    badge.load(renderer, state.themes.selected("effects"), grade);
    renderer.beginFrame(Color::rgb(0, 0, 0));
    badge.draw(renderer, {canvas::width / 2.f, canvas::height / 2.f}, size, 0);
    return ImageSurface(SDL_RenderReadPixels(native(renderer), nullptr));
  };
  const auto a = draw(Grade::A, 120);
  const int warm = samplePixel(a, 980, 480) & 255;
  expect(warm > 0 && badge.textColor().r == 15 &&
             (samplePixel(a, 994, 480) & 255) == warm &&
             !samplePixel(a, 1004, 480),
         "badge glow has independent placement, scale and tint");
  const auto b = draw(Grade::B, 60);
  const int cold = samplePixel(b, 970, 510) & 255;
  expect(cold > 0 && warm == cold * 4 && badge.textColor().r == 255 &&
             !samplePixel(b, 980, 480),
         "grade overrides prewarm and text color, inherits scaled offset");
  expect((samplePixel(draw(Grade::C, 120), 980, 480) & 255) == cold,
         "grade alpha blend replaces overlapping particles");
}

void checkHitAssets(dnx::AppState &state) {
  dnx::PlayfieldAssets assets;
  assets.loadHits(state.render, state.themes.selected("effects"));
  const auto &hits = assets.visuals().hits;
  expect(hits.flash.sprites[2].padXOffset == -120 &&
             hits.flash.referenceWidth == 300 &&
             hits.mixerFlash.pivot.x == .25f &&
             hits.mixerFlash.sprites[0].image.valid(),
         "theme resolves flash variants and mixer sprite");
  expect(hits.perfect[0].profile.burst == 3 &&
             hits.perfect[1].profile.burst == 2 &&
             hits.perfect[1].profile.scaleWithWidth &&
             !hits.mixer.profile.scaleWithWidth &&
             hits.hold[0].profile.emission == 4 &&
             hits.hold[1].profile.emission == 2 &&
             hits.hold[1].profile.releaseDuration == .25f &&
             !hits.hold[1].profile.scaleWithWidth,
         "pad profiles inherit and override the declared particle values");
}

void checkNoteAssets(dnx::AppState &state) {
  using namespace dnx;
  const auto &theme = state.themes.selected("folder");
  const auto &invalid = state.themes.selected("invalid").notes;
  expect(invalid.tailPivot == .3f && invalid.patternLength == 180,
         "invalid visual parameters fall back individually");
  expect(theme.notes.chordLength == 65 && theme.notes.patternLength == 120 &&
             theme.notes.tailPivot == .75f,
         "Hold style values are not paths");

  PlayfieldAssets assets;
  assets.loadNotes(state.render, theme, true);
  const auto &notes = assets.visuals().notes;
  expect(notes.tap.left.w == 18 && notes.tap.right.w == 30 &&
             notes.tap.body.h == 36 && notes.chainEmblem.w == 60 &&
             notes.chainEmblem.h == 54 && notes.holdChordFill.valid(),
         "note components retain the declared texture sizes");
  expect(notes.holdPattern.w == 1 && notes.holdingPattern.w == 30,
         "the theme provides normal and held fills separately");
  auto partial = theme;
  partial.overrides.erase("notes.hold.pattern.holding");
  PlayfieldAssets fallback;
  fallback.loadNotes(state.render, partial);
  expect(fallback.visuals().notes.holdPattern.w == 8 &&
             fallback.visuals().notes.holdingPattern.w == 30,
         "a missing held fill falls back to both default textures");
  PlayfieldAssets oversized;
  oversized.loadNotes(state.render, state.themes.selected("oversized"), true);
  expect(oversized.visuals().notes.tap.left.w == 180,
         "large artwork loads without resizing");
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  test::TempDirectory profile;
  const auto settings = profile.path / "settings.json";
  ViewerSettings preferences;
  preferences.gameplayTheme = "folder";
  preferences.save(settings);
  App app;
  expect(
      test::initApp(app, settings, StartupMode::Direct, {}, DNX_THEME_FIXTURES),
      "app loads isolated themes");
  auto &state = app.state();
  expect(
      state.settings.gameplayTheme == "folder" &&
          state.themes.entries.size() == 10,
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
  expect(state.themes.selected("invalid").file("layout.slider.body") ==
             builtin.file("layout.slider.body"),
         "external resource paths stay inside the theme");
  // The legacy text checks below still use the decoration page's font atlas.
  app.setStage(Stage::Decorations);
  app.runFor(0);
  checkThemeMedia(app);
  checkNoteAssets(state);
  checkField(state);
  checkHitAssets(state);
  checkGradeStyles(state);
  Chart chart;
  chart.barPerMin = 30;
  chart.songName = std::string(90, 'W') + " 長い曲名";
  chart.difficulty = "NORMAL";
  chart.notes.push_back({NoteId{1}, NoteType::Tap, .1f, 2.f, 1.f});
  state.session = game::Session(prepareChart(
      std::move(chart), {false, NarrowMode::Off, JudgeMode::Default}));
  state.session.start({});
  state.chartLoaded = true;
  checkProgress(state);
  checkTextStyles(state);
  checkHudColors(state);
  {
    UiAssets uiAssets;
    GameplayStage stage;
    const auto pixels = [&]() {
      ImageSurface image(SDL_RenderReadPixels(native(state.render), nullptr));
      expect(image != nullptr, "read gameplay frame");
      const auto *first = static_cast<const Uint8 *>(image->pixels);
      return std::vector<Uint8>(first, first + image->h * image->pitch);
    };
    const auto frame = [&](std::string id) {
      state.settings.gameplayTheme = std::move(id);
      uiAssets.load(state.render, state.theme());
      stage.enter(state, uiAssets);
      state.render.beginFrame(Color::rgb(10, 20, 30));
      stage.draw(state, 0);
      // Compare the playfield independently. The archive also tints its HUD
      // and the invalid fixture intentionally supplies a transparent score.
      const auto rect =
          state.render.viewport().pixelBounds({0, 144, 1920, 796});
      const SDL_Rect field{int(rect.x), int(rect.y), int(rect.w), int(rect.h)};
      ImageSurface image(SDL_RenderReadPixels(native(state.render), &field));
      expect(image != nullptr, "read playfield below HUD");
      const auto *first = static_cast<const Uint8 *>(image->pixels);
      return std::vector<Uint8>(first, first + image->h * image->pitch);
    };
    const auto original = frame("default");
    expect(frame("unlisted") == original,
           "undeclared conventional paths have no effect");
    expect(
        frame("invalid") == original,
        "inconsistent strip heights and invalid animations use built-in data");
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
    game::HitEffects effects;
    PlayfieldAssets assets;
    assets.loadHits(state.render, state.theme());
    const std::array judgments{NoteJudgment{Judgment::Perfect, .1}};
    const auto effect = [&](game::HitEffectLayer layer, double age) {
      state.render.beginFrame(Color::rgb(10, 20, 30));
      effects.draw(state.render.canvas(), assets.visuals().hits,
                   state.session.chart().notes, NoteSide::Center,
                   RegionType::None, .1 + age, 1, 1, judgments, layer);
      return pixels();
    };
    const auto clear = effect(game::HitEffectLayer::Flash, 1);
    expect(effect(game::HitEffectLayer::Flash, .02) != clear &&
               effect(game::HitEffectLayer::Flash, .1) == clear,
           "the themed flash follows its declared duration");
    expect(effect(game::HitEffectLayer::Particles, .1) != clear,
           "shortening the flash leaves the particle lifetime intact");
    GameplayEnding ending;
    game::EndingRenderer endingRenderer;
    ending.load(state.render, state.theme());
    near(ending.durations().failed, .5, 1e-6, "themed failure clip duration");
    near(ending.durations().fullCombo, 1, 1e-6, "themed combo clip duration");
    const auto renderEnding = [&](EndingKind kind, double elapsed) {
      state.render.beginFrame(Color::rgb(10, 20, 30));
      endingRenderer.draw(state.render.canvas(), ending.clips(),
                          {kind, elapsed});
      return pixels();
    };
    expect(renderEnding(EndingKind::FullCombo, 1) == clear,
           "no residual ending layer at the end of a clip");
    const auto inheritedAP = renderEnding(EndingKind::AllPerfect, 1.2);
    const auto customEnding = renderEnding(EndingKind::FullCombo, .5);
    ending.load(state.render, builtin);
    const auto defaultFade = ending.durations().failed;
    near(defaultFade,
         readAnimationJson(builtin.file("animations.ending.failed"))
             .at("duration")
             .get<double>(),
         1e-6, "the built-in fade follows the failure timeline");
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
    expect(ending.durations().failed == defaultFade &&
               renderEnding(EndingKind::Failed, .9) == failed,
           "a broken texture falls back with the whole animation including "
           "timing");
    expect(renderEnding(EndingKind::Cleared, 0) == clear,
           "ordinary clears have no overlay");
    GradeBadge badge;
    for (auto grade : {Grade::O, Grade::Y, Grade::X, Grade::S, Grade::A,
                       Grade::B, Grade::C, Grade::D, Grade::E, Grade::F}) {
      badge.load(state.render, state.theme(), grade);
      badge.load(state.render, builtin, grade);
    }
    const auto custom = frame("folder");
    expect(custom != original, "directory overrides Tap textures");
    expect(frame("archive") == custom,
           "ZIP and directory themes render the same Tap");
    expect(frame("partial") == original, "missing parts revert the full strip");
    expect(frame("corrupt") == original, "bad PNG reverts the full strip");
    expect(frame("missing") == original, "unknown ID uses built-in playfield");
    expect(frame("archive") == custom && frame("default") == original,
           "repeated theme switches restore the expected frame");

    state.audio.unload();
    const auto endingFrame = [&](bool fail) {
      state.settings.gameOptions.bleed = fail;
      state.settings.gameOptions.autoplay.mode =
          fail ? AutoMode::Off : AutoMode::FullAuto;
      state.rankHealth = 500;
      frame("effects");
      state.session.setPlaying(true);
      const PointerFrame input;
      state.session.step({input, .6, 0, true, {}, {}});
      expect(state.session.ending().active() &&
                 state.session.ending().failed() == fail,
             "simulate a completed chart with the requested outcome");
      state.render.beginFrame(Color::rgb(10, 20, 30));
      expect(stage.draw(state, 0) == ui::HudAction::None &&
                 hudView(state).mode == ui::HudMode::ReadOnly,
             "ending ignores all controls");
      return ImageSurface(SDL_RenderReadPixels(native(state.render), nullptr));
    };
    expect(samplePixel(endingFrame(false), 1910, 8) == 0xff00,
           "success leaves the HUD above the ending animation");
    expect(samplePixel(endingFrame(true), 1910, 8) != 0xff00,
           "failed ending hides the HUD");
  }
  app.shutdown();
  return 0;
}
