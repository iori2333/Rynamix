#include <algorithm>

#include <dnx/decoration_assets.h>
#include <dnx/ending_assets.h>
#include <dnx/game/playfield_renderer.h>
#include <dnx/gameplay_hud.h>
#include <dnx/grade_assets.h>
#include <dnx/json.h>
#include <dnx/platform.h>
#include <dnx/playfield_assets.h>
#include <dnx/stage_gameplay.h>
#include <dnx/tests/fixtures.h>
#include <dnx/ui_assets.h>
#include "app.h"

namespace {
struct Frame {
  explicit Frame(const dnx::Renderer &renderer)
      : viewport(renderer.viewport()), size(renderer.device().outputSize()),
        pixels(renderer.device().readPixels(0, 0, size)) {}

  dnx::render::Viewport viewport;
  dnx::render::Size size;
  std::vector<std::uint8_t> pixels;
};

int samplePixel(const Frame &image, float x, float y) {
  const auto pixel = image.viewport.toPixels({x, y});
  const auto offset =
      (std::size_t(pixel.y) * image.size.width + int(pixel.x)) * 4;
  const auto &rgba = image.pixels;
  return (rgba.at(offset) << 16) | (rgba.at(offset + 1) << 8) |
         rgba.at(offset + 2);
}

void checkThemeMedia(dnx::App &app) {
  using namespace dnx;
  auto &state = test::fixtureState(app);
  const auto &builtin = state.themes.entries.front();
  const auto &invalid = state.themes.selected("invalid");
  expect(invalid.file("icons.back") == builtin.file("icons.back"),
         "theme icons cannot escape the package");
  const auto rankPixel = [&] {
    UiAssets assets;
    assets.load(state.render, state.theme());
    state.render.beginFrame(Color::rgb(0, 0, 0));
    ui::Icon::draw(state.render.canvas(), assets.menuStyle(), ui::IconId::Rank,
                   {0, 0, 128, 128}, {1, 1, 1, 1});
    const auto p = state.render.viewport().toPixels({64, 64});
    const auto c = state.render.device().readPixel(int(p.x), int(p.y));
    return (int(std::lround(c.r * 255)) << 16) |
           (int(std::lround(c.g * 255)) << 8) | int(std::lround(c.b * 255));
  };

  state.settings.enabledThemes = {"archive"};
  app.onThemeStackChanged();
  app.runFor(0);

  expect(rankPixel() == 0xff0000,
         "rank uses the SVG declared in the ZIP theme");
  expect(
      dnx::ThemeLoader(state.render, state.theme()).image("startup.logo").w ==
              60 &&
          tint(state.theme().startupBackground) == tint({16, 32, 48, 255}) &&
          !state.theme().startupAnimation(),
      "startup uses the logo and background declared in the ZIP theme");
  state.audio.loadMusic(state.theme(), "audio.music.result");
  near(state.audio.duration(), .5, .01, "result music uses the ZIP override");
  state.audio.play(true);
  state.audio.playFailureSound();
  expect(state.audio.isFailureSoundPlaying(), "theme failure sample starts");

  state.settings.enabledThemes = {"invalid"};
  app.onThemeStackChanged();
  app.runFor(0);

  expect(!state.audio.isFailureSoundPlaying() && state.audio.isPlaying() &&
             state.audio.isLooping(),
         "theme switch releases old effects and keeps current music");
  near(state.audio.duration(), .5, .01,
       "theme switch does not replace current music");
  expect(rankPixel() == 0xffffff &&
             dnx::ThemeLoader(state.render, invalid).image("startup.logo").w ==
                 16 &&
             tint(invalid.startupBackground) == tint(Color::white()) &&
             tint(builtin.startupBackground) == tint(Color::white()) &&
             !builtin.startupAnimation(),
         "invalid SVG, PNG and startup background fall back to defaults");
  state.audio.loadMusic(invalid, "audio.music.result");
  near(state.audio.duration(), 3, .01,
       "invalid theme music falls back after decode");
  state.audio.playFailureSound();
  expect(state.audio.isFailureSoundPlaying(),
         "missing theme effect uses the default clip");

  // Multi-theme priority stacking: higher-priority theme overrides lower,
  // lower fills un-overridden slots, reversing order flips overlapping slots,
  // and corrupt higher slots fall through to lower valid layers before default.
  {
    const auto &archive = state.themes.selected("archive");
    const auto &visual = state.themes.selected("visual");
    const std::vector<std::string> stackAV{"archive", "visual"};
    const auto composedAV = state.themes.compose(stackAV);
    expect(composedAV.id == "archive+visual" &&
               composedAV.file("animations.flash.normal") ==
                   archive.file("animations.flash.normal") &&
               composedAV.file("icons.rank") == archive.file("icons.rank") &&
               composedAV.file("animations.ending.fc") ==
                   visual.file("animations.ending.fc"),
           "higher-priority theme overrides overlapping slots while lower "
           "theme supplies un-overridden slots");

    const std::vector<std::string> stackVA{"visual", "archive"};
    const auto composedVA = state.themes.compose(stackVA);
    expect(composedVA.id == "visual+archive" &&
               composedVA.file("animations.flash.normal") ==
                   visual.file("animations.flash.normal") &&
               composedVA.file("icons.rank") == archive.file("icons.rank") &&
               tint(composedVA.startupBackground) == tint({16, 32, 48, 255}),
           "reordering themes flips overlapping slot precedence while keeping "
           "lower-layer non-overlapping assets and startup settings");

    const std::vector<std::string> stackFallback{"invalid", "archive"};
    const auto composedFallback = state.themes.compose(stackFallback);
    expect(dnx::ThemeLoader(state.render, composedFallback)
                   .image("startup.logo")
                   .w == 60,
           "corrupt slot in higher-priority theme falls back to lower-priority "
           "valid theme before default");
  }

  state.audio.stop();
  state.settings.enabledThemes = {"folder"};
  app.onThemeStackChanged();
  app.runFor(0);
}

void checkField(dnx::AppState &state) {
  using namespace dnx;
  const auto &theme = state.themes.selected("effects");
  const auto &builtin = state.themes.selected("default");
  const auto slider = [&](const Theme &source) {
    return ThemeLoader(state.render, source)
        .group<2>("layout.slider", {"body", "frame"});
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
  {
    dnx::ThemeLoader loader(state.render, state.themes.selected("invalid"));
    assets.loadField(loader);
  }
  expect(fieldVisuals.edges.pianoTop == floorY - 3.5f &&
             fieldVisuals.edges.sideInnerX == x - 2.5f,
         "a malformed glow also restores the default core");
  expect(fieldVisuals.apGlow == tint({0, 255, 255}) &&
             fieldVisuals.fcGlow == tint({0, 255, 0}) &&
             fieldVisuals.missGlow.a == 0,
         "beat colors override independently of the line textures");
  Chart chart;
  chart.leftRegion = chart.rightRegion = RegionType::Mixer;
  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.draw(state.render.canvas(), fieldVisuals, chart, 0, Judgment::Miss);
  Frame image(state.render);
  expect(fieldVisuals.pianoLine.h == 7 && fieldVisuals.sideLine.h == 5 &&
             samplePixel(image, 960, floorY - 7) == 0 &&
             samplePixel(image, x - 7, 540) == 0,
         "a failed override leaves no glow on the default cores");

  // Scan across both joins between the piano caps and its middle.
  for (float xPos = 4; xPos <= 1916; xPos += 4.f) {
    expect(samplePixel(image, xPos, floorY) != 0, "continuous piano strip");
  }

  assets = {};
  {
    auto bare = theme;
    std::erase_if(bare.overrides, [](const auto &slot) {
      return slot.first.starts_with("layout.piano.glow.") ||
             slot.first.starts_with("layout.side.glow.");
    });
    ThemeLoader loader(state.render, bare, ThemeBatch::gameplay(bare));
    assets.loadField(loader);
    expect(fieldVisuals.pianoLine.h == 24 && fieldVisuals.sideLine.h == 16,
           "custom line cores work without glow declarations");
  }
  assets = {};
  {
    auto broken = theme;
    broken.overrides.erase("layout.piano.glow.left");
    broken.overrides.erase("layout.side.core.body");
    ThemeLoader loader(state.render, broken, ThemeBatch::gameplay(broken));
    assets.loadField(loader);
    expect(fieldVisuals.pianoLine.h == 7 && fieldVisuals.sideLine.h == 5,
           "incomplete layers revert entire lines");
  }
  assets = {};
  {
    ThemeLoader loader(state.render, theme, ThemeBatch::gameplay(theme));
    assets.loadField(loader);
  }
  const auto edges = fieldVisuals.edges;
  expect(fieldVisuals.apGlow == tint({255, 96, 0, 128}) &&
             fieldVisuals.missGlow == tint({0, 0, 0}),
         "loading a new field replaces the beat palette");
  expect(edges.sideInnerX == x - 8 && edges.pianoTop == floorY - 12,
         "only the core strip determines judgment line edges");
  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.draw(state.render.canvas(), fieldVisuals, chart, 0, Judgment::Miss);
  image = Frame(state.render);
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
    return Frame(state.render);
  };
  const auto load = [&](const char *id) {
    const auto &theme = state.themes.selected(id);
    assets.load(state.render, theme);
    hud.load(state.render, theme, assets);
    hud.enter(state);
  };
  load("effects");
  const auto middle = draw(.5);

  for (int x = 880; x < 926; ++x) {
    expect(samplePixel(middle, x, 8) == 0xff0000,
           "core body continues inside the wider glow head");
  }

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
  expect(samplePixel(original, 840, 2) == 0xffffff &&
             samplePixel(original, 840, 12) == 0,
         "default progress draws just the core");
  expect(samplePixel(fallback, 840, 2) == samplePixel(original, 840, 2),
         "mismatched glow heights revert both progress layers");
  auto bare = state.themes.selected("effects");
  bare.overrides.erase("layout.progress.glow.body");
  assets.load(state.render, bare);
  expect(assets.progress(state.render, bare).body.h == 8,
         "a partial progress glow reverts the whole strip");
  bare.overrides.erase("layout.progress.glow.head");
  assets.load(state.render, bare);
  const auto &strip = assets.progress(state.render, bare);
  expect(strip.body.h == 18 && strip.head.h == 18 && strip.head.w == 60,
         "a custom progress bar can omit both glow images");
  state.session.seek(saved);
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
    return Frame(state.render);
  };

  const auto has = [](const Frame &image, int left, int top, int right,
                      int bottom, int color) {
    for (int y = top; y < bottom; ++y) {
      for (int x = left; x < right; ++x) {
        if (samplePixel(image, float(x), float(y)) == color) {
          return true;
        }
      }
    }
    return false;
  };

  const auto themed = draw(false);
  expect(has(themed, 110, 15, 390, 140, 0x111213) &&
             has(themed, 1490, 15, 1810, 140, 0x212223),
         "themed score and combo appear at the playfield edges");
  expect(has(themed, 700, 940, 1220, 1040, 0x313233) &&
             has(themed, 30, 940, 400, 1080, 0x63b8ff) &&
             has(themed, 700, 995, 1220, 1080, 0x97b2c0),
         "theme title, author and global difficulty colors reach the rendered "
         "footer");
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
             has(draw(false), 700, 1000, 1220, 1080, 0x414243),
         "tutorial hint replaces the author with the theme subtitle color and "
         "suppresses health");

  state.settings.gameOptions.bleed = savedBleed;
  state.tutorial = savedTutorial;
}

void checkGradeStyles(dnx::AppState &state) {
  using namespace dnx;
  GradeAssets grades;
  auto &renderer = state.render;
  ThemeLoader loader(renderer, state.themes.selected("effects"));
  const auto draw = [&](Grade grade, float size) {
    const auto &badge = grades.badge(loader, grade);
    renderer.beginFrame(Color::rgb(0, 0, 0));
    badge.draw(
        renderer.canvas(),
        {(canvas::width - size) / 2, (canvas::height - size) / 2, size, size},
        0);
    return Frame(renderer);
  };

  const auto a = draw(Grade::A, 120);
  const int warm = samplePixel(a, 980, 480) & 255;
  const auto &badgeA = grades.badge(loader, Grade::A);
  expect(warm > 0 && badgeA.textColor().r == 15.f / 255 &&
             (samplePixel(a, 994, 480) & 255) == warm &&
             !samplePixel(a, 1004, 480),
         "badge glow has independent placement, scale and tint");

  const auto b = draw(Grade::B, 60);
  const int cold = samplePixel(b, 970, 510) & 255;
  expect(&grades.badge(loader, Grade::A) == &badgeA &&
             !badgeA.composition.layers.empty(),
         "loading another replay grade preserves the first badge");
  expect(cold > 0 && warm == cold * 4 &&
             grades.badge(loader, Grade::B).textColor().r == 1 &&
             !samplePixel(b, 980, 480),
         "grade overrides prewarm and text color, inherits scaled offset");

  expect((samplePixel(draw(Grade::C, 120), 980, 480) & 255) == cold,
         "grade alpha blend replaces overlapping particles");

  const auto s = draw(Grade::S, 120);
  const auto &badgeS = grades.badge(loader, Grade::S);
  expect(badgeS.composition.layers.size() == 3 &&
             (samplePixel(s, 980, 480) & 255) == warm &&
             (samplePixel(s, 920, 480) & 255) == cold,
         "extra grade emitters render independently alongside the badge");
}

void checkHitAssets(dnx::AppState &state) {
  dnx::PlayfieldAssets assets;
  {
    dnx::ThemeLoader loader(state.render, state.themes.selected("effects"));
    assets.loadHits(loader);
  }
  const auto &hits = assets.visuals().hits;
  expect(hits.flash[1][2].layers[0].y.sample(0) == -120 &&
             hits.flash[0][0].referenceWidth == 300 &&
             hits.mixerFlash.layers[0].pivot.x == .25f &&
             hits.mixerFlash.layers[0].texture.valid(),
         "theme resolves flash variants and mixer sprite");
  expect(hits.perfect[0].layers[0].particles->burst == 3 &&
             hits.perfect[1].layers[0].particles->burst == 2 &&
             hits.perfect[1].layers[0].particles->scaleCountWithWidth &&
             !hits.mixer.layers[0].particles->scaleCountWithWidth &&
             hits.hold[0].layers[0].particles->rate == 4 &&
             hits.hold[1].layers[0].particles->rate == 2 &&
             hits.hold[1].layers[0].particles->releaseDuration == .25f &&
             !hits.hold[1].layers[0].particles->scaleCountWithWidth,
         "pad variants inherit and override the declared particle values");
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
  {
    dnx::ThemeLoader loader(state.render, theme, ThemeBatch::gameplay(theme));
    assets.loadNotes(loader, true);
  }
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
  {
    dnx::ThemeLoader loader(state.render, partial,
                            ThemeBatch::gameplay(partial));
    fallback.loadNotes(loader);
  }
  expect(fallback.visuals().notes.holdPattern.w == 8 &&
             fallback.visuals().notes.holdingPattern.w == 30,
         "a missing held fill falls back to both default textures");
  PlayfieldAssets oversized;
  {
    dnx::ThemeLoader loader(state.render, state.themes.selected("oversized"));
    oversized.loadNotes(loader, true);
  }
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
  preferences.enabledThemes = {"folder"};
  preferences.save(settings);
  App app;
  expect(
      test::initApp(app, settings, StartupMode::Direct, {}, DNX_THEME_FIXTURES),
      "app loads isolated themes");
  app.setFrameMode(FrameMode::Unlimited, false);
  auto &state = test::fixtureState(app);
  expect(
      state.settings.enabledThemes == std::vector<std::string>{"folder"} &&
          state.theme().id == "folder" && state.themes.entries.size() == 10,
      "saved theme stack restored, invalid manifests skipped, directories win "
      "ties");
  const auto &builtin = state.themes.entries.front();
  expect(builtin.id == "default" && builtin.name == "Default" &&
             &state.themes.selected("") == &builtin,
         "the built-in package is loaded from its manifest and owns the "
         "default ID");
  app.runFor(0);
  const auto zipped = readAnimationJson(
      state.themes.selected("archive").file("animations.flash.normal"));
  expect(zipped.at("layers").at("beam").at("scale").at(0) == .75 &&
             zipped.at("layers").at("beam").at("opacity") == .5,
         "ZIP themes resolve sibling bases and override a single field");
  const auto gradeA = readAnimationJson(builtin.file("animations.grade.A"));
  expect(gradeA.at("textures").at("particle") == "textures/light.png" &&
             gradeA.at("textures").at("badge") == "textures/A.png",
         "a grade owns its badge and inherits the particle texture");
  auto decoration = readDecoration(
      DecorationEntry{ResourceId("themes/folder/sprite.json"), {}, "Test", {}});
  auto &anim = *decoration.animation;
  const auto spriteIs = [&](std::string_view path) {
    return anim.sprites().size() == 1 &&
           decoration.images.at(anim.sprites().front().image).path() == path;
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
  checkThemeMedia(app);
  checkNoteAssets(state);
  checkField(state);
  checkHitAssets(state);
  checkGradeStyles(state);
  Chart chart;
  chart.barPerMin = 30;
  chart.songName = std::string(90, 'W') + " 長い曲名";
  chart.author = "Test";
  chart.difficulty = "NORMAL";
  chart.notes.push_back({NoteId{1}, NoteType::Tap, .1f, 2.f, 1.f});
  state.session = game::Session(prepareChart(
      std::move(chart), {false, NarrowMode::Off, JudgeMode::Default}));
  state.session.start({});
  state.chartLoaded = true;
  checkProgress(state);
  checkHudColors(state);
  {
    UiAssets uiAssets;
    GameplayStage stage;
    const auto pixels = [&]() {
      auto &device = state.render.device();
      return device.readPixels(0, 0, device.outputSize());
    };
    const auto frame = [&](std::string id) {
      if (id == "default") {
        state.settings.enabledThemes.clear();
      } else {
        state.settings.enabledThemes = {std::move(id)};
      }
      state.refreshTheme();
      uiAssets.load(state.render, state.theme());
      stage.enter(state, uiAssets);
      state.render.beginFrame(Color::rgb(10, 20, 30));
      stage.draw(state, 0);
      // Compare the playfield independently. The archive also tints its HUD
      // and the invalid fixture intentionally supplies a transparent score.
      const auto rect =
          state.render.viewport().pixelBounds({0, 144, 1920, 796});
      return state.render.device().readPixels(int(rect.x), int(rect.y),
                                              {int(rect.w), int(rect.h)});
    };
    const auto original = frame("default");
    expect(frame("unlisted") == original,
           "undeclared conventional paths have no effect");
    expect(
        frame("invalid") == original,
        "inconsistent strip heights and invalid animations use built-in data");
    expect(frame("visual") == original,
           "animation overrides cannot replace the system beat pulse");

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
                           "ending.texture.splash", "ending.vertices"}) {
      expect(!builtin.defaults->contains(key) &&
                 !state.theme().overrides.contains(key),
             "standalone animation textures and buffers are not theme slots");
    }

    const auto inherited =
        readAnimationJson(state.theme().file("animations.ending.fc"));
    expect(inherited.at("textures").at("splash") == "base/splash.png",
           "inherited texture paths are relative to the declaring file");
    const auto &title = inherited.at("layers").at("title");
    expect(!inherited.contains("_base") &&
               inherited.at("layers").at("shade").at("opacity") == .25 &&
               inherited.at("opacity") == 1 && title.at("size").at(0) == 75 &&
               !title.contains("pos") && title.at("scale").at(1) == 1,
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
    {
      dnx::ThemeLoader loader(state.render, state.theme());
      assets.loadHits(loader);
    }
    const std::array judgments{NoteJudgment{Judgment::Perfect, .1}};
    const auto effect = [&](game::HitEffectLayer layer, double age) {
      state.render.beginFrame(Color::rgb(10, 20, 30));
      effects.draw(state.render.canvas(), assets.visuals().hits,
                   state.session.chart().notes, NoteSide::Center, std::nullopt,
                   .1 + age, 1, 1, judgments, layer);
      return pixels();
    };
    const auto clear = effect(game::HitEffectLayer::Flash, 1);
    expect(effect(game::HitEffectLayer::Flash, .02) != clear &&
               effect(game::HitEffectLayer::Flash, .1) == clear,
           "the themed flash follows its declared duration");
    expect(effect(game::HitEffectLayer::Particles, .1) != clear,
           "shortening the flash leaves the particle lifetime intact");
    EndingAssets ending;
    game::EndingRenderer endingRenderer;
    {
      dnx::ThemeLoader loader(state.render, state.theme());
      ending.load(loader);
    }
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
    {
      dnx::ThemeLoader loader(state.render, builtin);
      ending.load(loader);
    }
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
    {
      dnx::ThemeLoader loader(state.render, state.themes.selected("invalid"));
      ending.load(loader);
    }
    expect(renderEnding(EndingKind::AllPerfect, 1.2) == ap,
           "broken ending definitions fall back to the built-in scene");
    {
      dnx::ThemeLoader loader(state.render, state.themes.selected("corrupt"));
      ending.load(loader);
    }
    expect(renderEnding(EndingKind::FullCombo, 1.2) == fc,
           "truncated vertex data falls back to the built-in geometry");
    expect(ending.durations().failed == defaultFade &&
               renderEnding(EndingKind::Failed, .9) == failed,
           "a broken texture falls back with the whole animation including "
           "timing");
    expect(renderEnding(EndingKind::Cleared, 0) == clear,
           "ordinary clears have no overlay");

    const auto custom = frame("folder");
    expect(custom != original, "directory overrides Tap textures");
    expect(frame("archive") == custom,
           "ZIP and directory themes render the same Tap");
    expect(frame("partial") == original, "missing parts revert the full strip");
    expect(frame("corrupt") == original, "bad PNG reverts the full strip");
    expect(frame("missing") == original, "unknown ID uses built-in playfield");
    expect(frame("default") == original,
           "switching back restores the built-in frame");

    state.audio.unload();
    const auto endingPixel = [&](bool fail) {
      state.settings.gameOptions.bleed = fail;
      state.settings.gameOptions.autoplay.mode =
          fail ? AutoMode::Off : AutoMode::FullAuto;
      state.rankHealth = 500;
      state.settings.enabledThemes = {"effects"};
      state.refreshTheme();
      uiAssets.load(state.render, state.theme());
      stage.enter(state, uiAssets);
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
      const auto p = state.render.viewport().toPixels({1910, 8});
      const auto c = state.render.device().readPixel(int(p.x), int(p.y));
      return (int(std::lround(c.r * 255)) << 16) |
             (int(std::lround(c.g * 255)) << 8) | int(std::lround(c.b * 255));
    };
    expect(endingPixel(false) == 0xff00,
           "success leaves the HUD above the ending animation");
    expect(endingPixel(true) != 0xff00, "failed ending hides the HUD");
  }
  app.shutdown();
  return 0;
}
