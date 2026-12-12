#include "dnx/app.h"
#include "dnx/decoration_animation.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/gameplay_hud.h"
#include "dnx/hit_effects.h"
#include "dnx/json.h"
#include "dnx/note_renderer.h"
#include "dnx/stage_gameplay.h"
#include "dnx/ui_widgets.h"
#include "fixtures.h"
#include <algorithm>
#include <imgui.h>
#include <imgui_impl_sdlrenderer3.h>

namespace {
int samplePixel(const dnx::ImageSurface &image, float x, float y) {
  Uint8 r, g, b, a;
  expect(image != nullptr, "read rendered frame");
  expect(SDL_ReadSurfacePixel(image.get(), int((960 + x) * image->w / 1920),
                              int((540 - y) * image->h / 1080), &r, &g, &b, &a),
         "sample gameplay pixel");
  return (r << 16) | (g << 8) | b;
}

void checkField(dnx::AppState &state) {
  using namespace dnx;
  const auto &layout = state.layout;
  const auto &theme = state.themes.selected("effects");
  const auto &builtin = state.themes.selected("default");
  const auto slider = [&](const GameplayTheme &source) {
    return source.group<2>(state.render, "layout.slider", {"body", "frame"});
  };
  const auto fallback = slider(state.themes.selected("corrupt"));
  const auto original = slider(builtin);
  expect(fallback[0].w == original[0].w && fallback[1].h == original[1].h,
         "inconsistent slider canvases revert both layers");
  FieldRenderer field;
  field.loadAnimations();
  const float x = layout.sideLine.center.x;
  const float floorY = layout.pianoLine.center.y;
  field.load(state.render, state.themes.selected("invalid"), layout);
  expect(field.lineEdges().pianoTop == floorY + 3.5f &&
             field.lineEdges().sideInnerX == x - 2.5f,
         "a malformed glow also restores the default core");
  Chart chart;
  chart.leftRegion = chart.rightRegion = RegionType::Mixer;
  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.draw(state.render, layout, chart, 0, Judgment::Miss);
  ImageSurface image(SDL_RenderReadPixels(state.render.handle(), nullptr));
  for (int offset = -7; offset <= 7; ++offset) {
    expect(samplePixel(image, 0, floorY + offset) &&
               samplePixel(image, x + offset, 0) &&
               samplePixel(image, -x + offset, 0),
           "no exposed background between the default line cores and glows");
  }

  // Scan across both joins between the piano caps and its middle.
  for (float xPos = -956; xPos <= 956; xPos += .5f)
    expect(samplePixel(image, xPos, floorY) != 0, "continuous piano strip");

  field.load(state.render, theme, layout);
  const auto edges = field.lineEdges();
  expect(edges.sideInnerX == x - 8 && edges.pianoTop == floorY + 12,
         "only the core strip determines judgment line edges");
  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.draw(state.render, layout, chart, 0, Judgment::Miss);
  image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
  const int blended = samplePixel(image, 0, floorY);
  expect(std::abs((blended >> 16) - 128) <= 2 &&
             std::abs(((blended >> 8) & 255) - 64) <= 2 && !(blended & 255),
         "50% red over 50% green keeps straight alpha after composition");
  expect(samplePixel(image, -948, floorY) == 0xff00ff &&
             samplePixel(image, -928, floorY) == blended &&
             samplePixel(image, 928, floorY) == 0x00ffff &&
             samplePixel(image, 900, floorY) == blended,
         "precomposed strip preserves asymmetric end caps");

  state.render.beginFrame(Color::rgb(0, 0, 0));
  field.drawSliders(state.render, layout, chart, SliderLayer::Frame);
  image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
  expect(samplePixel(image, x - 22, 0) == 0xff0000 &&
             samplePixel(image, -x + 22, 0) == 0xff0000 &&
             samplePixel(image, x + 22, 0) == 0xff &&
             samplePixel(image, -x - 22, 0) == 0xff,
         "slider frame uses its full canvas and mirrors on the left");
  field.drawSliders(state.render, layout, chart, SliderLayer::Body);
  image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
  expect(samplePixel(image, x - 35, 0) == 0xff00 &&
             samplePixel(image, -x, 0) == 0xff00,
         "slider body can cover the frame beyond the old crop");

  const auto drawField = [&] {
    state.render.beginFrame(Color::rgb(255, 255, 255));
    field.draw(state.render, layout, chart, 0, Judgment::Perfect);
    image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
  };
  drawField();
  for (const float wall : {-x, x}) {
    expect(samplePixel(image, wall, 0) == 0xff &&
               samplePixel(image, wall + 16, 0) == 0xffff00,
           "the side core sits above its glow");
    expect(samplePixel(image, wall, edges.pianoTop - 6) ==
                   samplePixel(image, 0, edges.pianoTop - 6) &&
               (samplePixel(image, wall, edges.pianoTop + 6) & 0xff00) != 0 &&
               (samplePixel(image, wall, edges.pianoTop + 6) & 0xff) != 0,
           "the piano glow covers the ends of both side lines");
  }
  chart.barPerMin = 30;
  chart.notesRight.push_back({NoteId{2}, NoteType::Tap, .25f, 2, 1});
  field.update(chart, 0, 0);
  field.update(chart, .08, .16);
  drawField();
  const auto blue = [&](float px, float py) {
    return samplePixel(image, px, py) & 255;
  };
  expect(blue(x + 60, edges.pianoTop + 6) < blue(-x - 60, edges.pianoTop + 6) &&
             blue(x + 60, edges.pianoTop - 6) ==
                 blue(-x - 60, edges.pianoTop - 6),
         "the side shade extends into the glow but stops above the core");

  NoteRenderer notes;
  chart.notes.push_back({NoteId{1}, NoteType::Bar, .25f, 0, 0});
  notes.prepareMeasureGuides(chart);
  state.render.beginFrame(Color::rgb(0, 0, 0));
  notes.drawMeasureGuides(state.render, layout, edges, chart, 0, 1, false, 1);
  image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
  const float y = layout.pianoMovement().at(.25, 0, 0).y;
  expect(samplePixel(image, edges.sideInnerX - 8, y) &&
             !samplePixel(image, edges.sideInnerX + 8, y) &&
             samplePixel(image, x / 2, edges.pianoTop + 8) &&
             !samplePixel(image, x / 2, edges.pianoTop - 8),
         "measure guides stop at both themed line edges");
}

void checkProgress(dnx::AppState &state) {
  using namespace dnx;
  GameplayHud hud;
  const auto saved = state.nowBars;
  const double length = state.audio.isLoaded()
                            ? chartBars(state.audio.duration(), state.chart)
                            : state.chart.lastNoteTime();
  const auto draw = [&](double fraction) {
    state.nowBars = fraction * length;
    state.render.beginFrame(Color::rgb(0, 0, 0));
    ImGui::NewFrame();
    hud.draw(state, Score{}, Health{}, 0, false);
    ImGui::Render();
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(),
                                          state.render.handle());
    return ImageSurface(SDL_RenderReadPixels(state.render.handle(), nullptr));
  };
  hud.load(state.render, state.themes.selected("effects"));
  const auto middle = draw(.5);
  for (int x = -80; x < -34; ++x)
    expect(samplePixel(middle, x, 532) == 0xff0000,
           "core body continues inside the wider glow head");
  expect(samplePixel(middle, -120, 532) == 0xff0000 &&
             samplePixel(middle, -120, 508) == 0xff,
         "progress core covers only the top of its glow");
  expect(samplePixel(middle, -48, 532) == 0xff0000 &&
             samplePixel(middle, -48, 508) == 0xffff00 &&
             samplePixel(middle, 18, 532) == 0xff00 &&
             samplePixel(middle, 48, 508) == 0xffff00,
         "progress heads of different widths center on the same time");
  expect(samplePixel(draw(0), -950, 532) == 0xff00 &&
             samplePixel(draw(1), 950, 532) == 0xff00,
         "progress heads stay visible at both ends");
  hud.load(state.render, state.themes.selected("invalid"));
  const auto fallback = draw(.5);
  hud.load(state.render, state.themes.selected("default"));
  const auto original = draw(.5);
  for (int y = 539; y >= 528; --y)
    expect(samplePixel(original, -120, y) != 0,
           "the default progress glow meets the core");
  expect(samplePixel(fallback, -120, 538) == samplePixel(original, -120, 538),
         "mismatched glow heights revert both progress layers");
  state.nowBars = saved;
}

void checkHudColors(dnx::AppState &state) {
  using namespace dnx;
  const auto &invalid = state.themes.selected("invalid").hudColors;
  expect(invalid.title.r == 239 && invalid.icon.g == 247 &&
             invalid.score.r == 171 && invalid.score.a == 0 &&
             invalid.combo.a == 255,
         "bad and missing HUD colors fall back independently");
  const auto savedTitle = state.chart.songName;
  const auto savedBleed = state.settings.gameOptions.bleed;
  const auto savedTutorial = state.tutorial;
  state.settings.gameOptions.bleed = true;
  state.chart.songName = std::string(90, 'W') + " 長い曲名";
  GameplayHud hud;
  const auto draw = [&](const char *id, bool tutorial) {
    state.tutorial = tutorial;
    hud.load(state.render, state.themes.selected(id));
    hud.reset();
    hud.update(true, .11);
    state.render.beginFrame(Color::rgb(0, 0, 0));
    ImGui::NewFrame();
    hud.draw(state, Score{}, Health{}, 123);
    const auto &vertices = ImGui::GetForegroundDrawList()->VtxBuffer;
    std::vector<ImDrawVert> result(vertices.begin(), vertices.end());
    ImGui::EndFrame();
    return result;
  };
  const auto original = draw("default", false);
  const auto themed = draw("archive", false);
  expect(std::ranges::equal(original, themed,
                            [](const auto &a, const auto &b) {
                              return a.pos.x == b.pos.x && a.pos.y == b.pos.y;
                            }),
         "HUD colors leave text, gradients and pause controls in place");
  const auto has = [](const auto &vertices, ImU32 color) {
    return std::ranges::find(vertices, color, &ImDrawVert::col) !=
           vertices.end();
  };
  expect(has(themed, IM_COL32(17, 18, 19, 255)) &&
             has(themed, IM_COL32(33, 34, 35, 255)) &&
             has(themed, IM_COL32(49, 50, 51, 255)) &&
             has(themed, ui::difficultyColor("NORMAL")),
         "score, combo and song title use the theme, difficulty stays global");
  expect(has(themed, IM_COL32(97, 98, 99, 160)) &&
             has(themed, IM_COL32(113, 114, 115, 204)),
         "top and health gradients have independent RGBA colors");
  expect(has(themed, IM_COL32(81, 82, 83, 128)) &&
             has(themed, IM_COL32(81, 82, 83, 64)) &&
             has(themed, IM_COL32(129, 130, 131, 64)),
         "fixed pause fade multiplies the icon and overlay alpha");
  expect(has(draw("archive", true), IM_COL32(65, 66, 67, 255)),
         "tutorial hint uses the subtitle color");
  state.chart.songName = savedTitle;
  state.settings.gameOptions.bleed = savedBleed;
  state.tutorial = savedTutorial;
}

void checkFlashes(dnx::AppState &state) {
  using namespace dnx;
  HitEffects effects;
  effects.load(state.render, state.themes.selected("effects"));
  const std::array notes{Note{NoteId{1}, NoteType::Tap, 0, 1.5f, 2}};
  const float x = state.layout.sideLine.center.x;
  const float y = state.layout.pianoLine.center.y;
  const auto draw = [&](NoteSide side, Judgment judgment,
                        RegionType region = RegionType::None) {
    const std::array judgments{NoteJudgment{judgment, 0}};
    state.render.beginFrame(Color::rgb(0, 0, 0));
    effects.draw(state.render, notes, side, region, state.layout, .1, 1, 1,
                 judgments, HitEffectLayer::Flash, ParticleDetail::Off);
    return ImageSurface(SDL_RenderReadPixels(state.render.handle(), nullptr));
  };
  for (auto result : {Judgment::Perfect, Judgment::Good, Judgment::Miss}) {
    const int i = static_cast<int>(result);
    const int color = 0xff0000 >> (8 * i);
    const float offset = 40.f * (i + 1) + 10;
    const auto piano = draw(NoteSide::Center, result);
    expect(samplePixel(piano, 34, y + offset) == color &&
               samplePixel(piano, 46, y + offset) == 0,
           "flash uses judgment placement and note width");
    expect(samplePixel(draw(NoteSide::Right, result), x - offset, 0) == color &&
               samplePixel(draw(NoteSide::Left, result), -x + offset, 0) ==
                   color,
           "pad flash uses mirrored offsets");
  }
  for (auto side : {NoteSide::Left, NoteSide::Right}) {
    const auto mixer = draw(side, Judgment::Perfect, RegionType::Mixer);
    const float wall = side == NoteSide::Left ? -x : x;
    expect(samplePixel(mixer, wall, 30) == 0xffffff &&
               !samplePixel(mixer, wall, -30) &&
               !samplePixel(draw(side, Judgment::Miss, RegionType::Mixer), wall,
                            30),
           "Mixer flash uses its own pivot and skips misses");
  }
}

void checkGradeStyles(dnx::AppState &state) {
  using namespace dnx;
  GradeBadge badge;
  auto &renderer = state.render;
  const auto draw = [&](Grade grade, float size) {
    badge.load(renderer, state.themes.selected("effects"), grade);
    renderer.beginFrame(Color::rgb(0, 0, 0));
    badge.draw(renderer, {renderer.logicalW() / 2.f, renderer.logicalH() / 2.f},
               size, 0);
    return ImageSurface(SDL_RenderReadPixels(renderer.handle(), nullptr));
  };
  const auto a = draw(Grade::A, 120);
  const int warm = samplePixel(a, 20, 60) & 255;
  expect(warm > 0 && badge.textColor().r == 15 &&
             (samplePixel(a, 34, 60) & 255) == warm && !samplePixel(a, 44, 60),
         "badge glow has independent placement, scale and tint");
  const auto b = draw(Grade::B, 60);
  const int cold = samplePixel(b, 10, 30) & 255;
  expect(cold > 0 && warm == cold * 4 && badge.textColor().r == 255 &&
             !samplePixel(b, 20, 60),
         "grade overrides prewarm and text color, inherits scaled offset");
  expect((samplePixel(draw(Grade::C, 120), 20, 60) & 255) == cold,
         "grade alpha blend replaces overlapping particles");
}

void checkParticles(dnx::AppState &state) {
  using namespace dnx;
  const auto &theme = state.themes.selected("effects");
  AnimationLoader loader(state.render);
  const auto burst = ParticleProfile::read(
      loader.load(theme.file("animations.hit.perfect")), ParticleMode::Burst);
  const auto hold =
      ParticleProfile::read(loader.load(theme.file("animations.hit.hold")));
  expect(burst.burstCount(1e10f) == 4096 && hold.emissionRate(1e10f) == 4096,
         "limit particle amounts after multiplying by width");
  HitEffects effects;
  effects.load(state.render, theme);
  std::array notes{Note{NoteId{1}, NoteType::Tap, 0, 1.5f, 2, NoteId{2}},
                   Note{NoteId{2}, NoteType::Sub, 2, 1.5f, 2}};
  std::array<NoteJudgment, 2> judgments{NoteJudgment{Judgment::Perfect, 0},
                                        NoteJudgment{}};
  ImageSurface image;
  const auto draw = [&](NoteSide side, double age,
                        ParticleDetail detail = ParticleDetail::More,
                        RegionType region = RegionType::None) {
    state.render.beginFrame(Color::rgb(0, 0, 0));
    effects.draw(state.render, notes, side, region, state.layout, age, 1, 1,
                 judgments, HitEffectLayer::Particles, detail);
    image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
  };
  const float x = state.layout.sideLine.center.x,
              y = state.layout.pianoLine.center.y;
  const auto brightness = [&](float px, float py) {
    return samplePixel(image, px, py) & 255;
  };
  draw(NoteSide::Right, .1, ParticleDetail::More, RegionType::Mixer);
  const int one = brightness(x, 0);
  expect(one > 0 && one < 20, "a fixed Mixer burst ignores width");
  draw(NoteSide::Center, .1);
  expect(brightness(40, y) == 6 * one && brightness(20, y) == 0,
         "burst position uses its own reference width, count uses chart width");
  draw(NoteSide::Left, .1);
  expect(brightness(-x, -144) == 4 * one,
         "pad overrides burst and inherits width scaling");
  draw(NoteSide::Center, .1, ParticleDetail::Less);
  expect(brightness(40, y) == 2 * one,
         "reduced detail samples every third particle");
  draw(NoteSide::Center, .1, ParticleDetail::Off);
  expect(brightness(40, y) == 0, "particle detail off");
  judgments[0].result = Judgment::Good;
  notes[0].type = NoteType::Hold;
  draw(NoteSide::Center, .125);
  expect(brightness(40, y) == 0 && brightness(90, y) == one,
         "zero Good burst and Hold position scaled before the fixed offset");
  draw(NoteSide::Right, .5);
  expect(brightness(x + 40, 0) == one && brightness(x, 40) == 0,
         "pad emission and local velocity keep the supplied rotation");
  judgments[1] = {Judgment::Miss, .5};
  draw(NoteSide::Center, .7);
  expect(brightness(136, y) > 0, "Hold continues after interruption");
  draw(NoteSide::Center, .8);
  expect(brightness(144, y) == 0,
         "Hold ends at its configured release duration");
  judgments[1] = {Judgment::Perfect, .5};
  draw(NoteSide::Center, .6);
  expect(brightness(128, y) == 0,
         "a successful tail stops Hold emission immediately");
}

void checkNoteSizing(dnx::AppState &state) {
  using namespace dnx;
  const auto &theme = state.themes.selected("folder");
  const auto &invalid = state.themes.selected("invalid").notes;
  expect(invalid.tailPivot == .7f && invalid.patternLength == 180 &&
             invalid.holdingTint[1] == 1.6f,
         "invalid visual parameters fall back individually");
  expect(theme.notes.chordLength == 65 && theme.notes.patternLength == 120 &&
             theme.notes.tailPivot == .25f,
         "Hold style values are not paths");

  NoteRenderer renderer;
  renderer.load(state.render, theme, true);
  // Sample along the local width and travel axes at the judgment line.
  ImageSurface image;
  NoteSide side = NoteSide::Center;
  const auto draw = [&](NoteType type, float width, bool highlight = false,
                        bool emblem = true, bool held = false,
                        float end = .125f, double breakAge = 0) {
    const float start = 2.5f - width / 2;
    const std::array notes{Note{NoteId{1}, type, 0, start, width, NoteId{2}},
                           Note{NoteId{2}, NoteType::Sub, end, start, width}};
    std::array<NoteJudgment, 2> judgments{};
    if (held)
      judgments[0].result = Judgment::Perfect;
    if (breakAge > 0)
      judgments[1] = {Judgment::Miss, -breakAge / 2};
    const std::array<std::uint8_t, 2> highlights{
        static_cast<std::uint8_t>(highlight), 0};
    state.render.beginFrame(Color::rgb(0, 0, 0));
    renderer.draw(state.render, notes, side, state.layout, 0, .04f, 1, 30,
                  judgments,
                  type == NoteType::Hold ? NoteLayer::Hold : NoteLayer::Regular,
                  1, false, emblem, highlights);
    image.reset(SDL_RenderReadPixels(state.render.handle(), nullptr));
    expect(image != nullptr, "read note render");
  };
  const auto sample = [&](float across, float along = 0) {
    const bool center = side == NoteSide::Center;
    const float x = center ? across
                           : (state.layout.sideLine.center.x - along) *
                                 (side == NoteSide::Left ? -1 : 1);
    const float y = center ? state.layout.pianoLine.center.y + along : across;
    return samplePixel(image, x, y);
  };
  constexpr int red = 0xff0000, green = 0x00ff00, blue = 0x0000ff;
  draw(NoteType::Tap, 1);
  expect(sample(-141) == red && sample(-126) == green && sample(126) == blue &&
             sample(0, 14) == green && sample(0, 21) == 0,
         "unequal Tap caps and height come from the PNGs");
  // A 42-unit Tap with 18- and 30-unit caps has a -6-unit body.
  // The transparent chord cap exposes the reverse span over the left cap.
  draw(NoteType::Tap, .14f, true);
  expect(sample(-12) == red && sample(-6) == green && sample(-6, 14) == green,
         "narrow notes retain full height and draw their negative middle");
  draw(NoteType::Chain, 1);
  expect(sample(0, 23) == 0xffffff && sample(34) == green,
         "the centered emblem uses its own width and height");
  draw(NoteType::Chain, 1, false, false);
  expect(sample(0) == green && sample(0, 23) == 0,
         "turning off the emblem closes the center gap");
  draw(NoteType::Hold, 1);
  expect(sample(-140, 80) == red && sample(130, 80) == blue &&
             (sample(0, 80) >> 8) > 170 && sample(0, 256) == green,
         "Hold rail widths, fill opacity and tail pivot follow the theme");
  draw(NoteType::Hold, 1, false, true, true);
  expect((sample(0, 80) >> 8) > 70 && (sample(0, 80) >> 8) < 120,
         "holding tint applies on top of pattern opacity");
  draw(NoteType::Hold, 1, false, true, true, .125f, .25);
  expect((sample(0, 80) >> 8) > 30 && (sample(0, 80) >> 8) < 65,
         "a broken Hold fades with the configured opacity");
  draw(NoteType::Hold, 1, true, true, false, .001f);
  expect(sample(0, 44) == green && sample(0, 59) == 0,
         "short Holds use the actual head and tail extents");
  // A fractional presentation scale exposes seams hidden at the logical size.
  auto *device = state.render.handle();
  Texture target;
  target.tex = SDL_CreateTexture(device, SDL_PIXELFORMAT_RGBA8888,
                                 SDL_TEXTUREACCESS_TARGET, 1366, 768);
  auto *previous = SDL_GetRenderTarget(device);
  expect(target.valid() && SDL_SetRenderTarget(device, target.tex) &&
             SDL_SetRenderLogicalPresentation(
                 device, state.render.logicalW(), state.render.logicalH(),
                 SDL_LOGICAL_PRESENTATION_LETTERBOX),
         "prepare fractional-scale note target");
  for (auto lane : noteSides) {
    side = lane;
    const bool center = side == NoteSide::Center;
    const float distance = (center ? state.layout.pianoMovement().start.y -
                                         state.layout.pianoLine.center.y
                                   : state.layout.sideLine.center.x) /
                           2;
    for (const float width : {.38f, 1.033f}) {
      const float half = width * (center ? 150 : 72);
      for (auto type : {NoteType::Tap, NoteType::Chain, NoteType::Hold}) {
        const bool hold = type == NoteType::Hold;
        draw(type, width, hold, true, false, .25f);
        for (float x = -half + 4; x < half - 4; x += .5f) {
          expect(sample(x) != 0, "fractional-scale strip join");
          if (hold)
            expect(sample(x, distance) != 0, "fractional-scale Hold tail");
        }
        if (hold && half > 60) {
          for (float y = 2; y < distance - 2; y += .5f)
            expect((sample(-half + 5, y) & red) &&
                       (sample(half - 5, y) & blue) && sample(0, y),
                   "continuous Hold rails, accent and tiled fill");
        }
      }
    }
  }
  expect(SDL_SetRenderTarget(device, previous), "restore gameplay target");

  // Make every fixed part larger than the available note width.
  renderer = {};
  renderer.load(state.render, state.themes.selected("oversized"), true);
  for (auto lane : noteSides) {
    side = lane;
    for (auto type : {NoteType::Tap, NoteType::Chain, NoteType::Hold}) {
      for (const float width : {.5f, .1f}) {
        draw(type, width, true);
        const float half = width * (lane == NoteSide::Center ? 150 : 72);
        expect(sample(-half - 4) == 0 && sample(half + 4) == 0 &&
                   sample(0) != 0,
               "oversized artwork stays within the chart width on every lane");
        for (float x = -half + 3; x <= half - 3; x += 1)
          expect(sample(x) != 0, std::format("gap in lane {} type {} at {}/{}",
                                             int(lane), int(type), x, width));
      }
    }
  }
}
} // namespace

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
  for (const auto id : {"invalid", "default", "folder"}) {
    state.settings.gameplayTheme = id;
    app.runFor(0);
  }
  checkNoteSizing(state);
  checkField(state);
  checkFlashes(state);
  checkGradeStyles(state);
  checkParticles(state);
  state.chart = {};
  state.chart.barPerMin = 30;
  state.chart.songName = "Theme";
  state.chart.difficulty = "NORMAL";
  state.chart.notes.push_back({NoteId{1}, NoteType::Tap, .1f, 2.f, 1.f});
  state.chartLoaded = true;
  checkProgress(state);
  checkHudColors(state);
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
    expect(frame("archive") == custom,
           "ZIP and directory themes render the same Tap");
    expect(frame("partial") == original, "missing parts revert the full strip");
    expect(frame("corrupt") == original, "bad PNG reverts the full strip");
    expect(frame("missing") == original, "unknown ID uses built-in HUD");
    expect(frame("archive") == custom && frame("default") == original,
           "repeated theme switches restore the expected frame");
  }
  app.shutdown();
  return 0;
}
