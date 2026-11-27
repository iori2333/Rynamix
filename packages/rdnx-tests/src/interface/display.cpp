#include "dnx/app.h"
#include "dnx/field_renderer.h"
#include "dnx/gameplay_ending.h"
#include "dnx/hit_effects.h"
#include "dnx/note_renderer.h"
#include "dnx/stage_gameplay.h"
#include "dnx/stage_results.h"
#include "dnx/ui.h"
#include "dnx/ui_text.h"
#include "scenarios.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <imgui.h>
#include <imgui_internal.h>
#include <print>
#include <stdexcept>
#include <string_view>

namespace {
constexpr float languageRowHeight = 100;

ImGuiWindow &scrollWindow(std::string_view name) {
  for (auto *window : ImGui::GetCurrentContext()->Windows) {
    if (window->Active &&
        std::string_view(window->Name).find(name) != std::string_view::npos &&
        window->ScrollMax.y > 0) {
      return *window;
    }
  }
  throw std::runtime_error(std::format("Scrollable window '{}' missing", name));
}

void exerciseTouchUi(dnx::App &app) {
  app.runFor(.1);
  app.runFor(0);
  auto &songs = scrollWindow("/##songs");
  ImGui::SetScrollY(&songs, 0);
  app.runFor(0);
  const auto song = app.state().settings.librarySelection.songKey;
  auto now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 200, 520, now - 61 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 200, 468, now - 41 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 200, 412, now - 21 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 200, 412, now);
  app.runFor(0);
  const auto onRelease = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y > onRelease + 20,
         "the song list keeps scrolling after a finger fling");
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 200, 412, now);
  finger(app, SDL_EVENT_FINGER_UP, 200, 412, now);
  app.runFor(0);
  const auto stopped = songs.Scroll.y;
  app.runFor(.06);
  expect(songs.Scroll.y == stopped &&
             app.state().settings.librarySelection.songKey == song,
         "a swipe or a tap to stop inertia never selects a song");

  app.setStage(dnx::Stage::Settings);
  app.runFor(.08);
  auto &settings = scrollWindow("/##settingsOptions");
  const float percent = app.state().settings.gameplayBackgroundTransparency;
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 336 + languageRowHeight,
         now - 60 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_MOTION, 315, 210 + languageRowHeight,
         now - 30 * SDL_NS_PER_MS);
  finger(app, SDL_EVENT_FINGER_UP, 315, 210 + languageRowHeight, now);
  app.runFor(.06);
  expect(settings.Scroll.y > 60 &&
             app.state().settings.gameplayBackgroundTransparency == percent,
         "a vertical swipe starting on a slider scrolls without editing it");

  app.touchUi().cancel();
  ImGui::SetScrollY(&settings, 0);
  app.runFor(.06);
  now = SDL_GetTicksNS();
  finger(app, SDL_EVENT_FINGER_DOWN, 300, 336 + languageRowHeight, now);
  finger(app, SDL_EVENT_FINGER_MOTION, 850, 343 + languageRowHeight,
         now + 20 * SDL_NS_PER_MS);
  app.runFor(.06);
  finger(app, SDL_EVENT_FINGER_UP, 850, 343 + languageRowHeight, SDL_GetTicksNS());
  app.runFor(.06);
  expect(settings.Scroll.y == 0 &&
             app.state().settings.gameplayBackgroundTransparency > .65f,
         "a horizontal slider drag edits its value without scrolling");
}
} // namespace

void runDisplay(dnx::App &app, const std::filesystem::path &settingsFile) {
  using namespace dnx;
  app.setFrameMode(FrameMode::Fps60, false);
  exerciseTouchUi(app);
  click(app, 300, 336 + languageRowHeight, true);
  const float transparency =
      app.state().settings.gameplayBackgroundTransparency;
  expect(transparency > .15f && transparency < .3f,
         "background transparency slider accepts touch");
  expect(std::abs(
             ViewerSettings::load(settingsFile).gameplayBackgroundTransparency -
             transparency) < .001f,
         "background transparency persists after editing");
  click(app, 930, 429 + languageRowHeight, true);
  expect(!app.state().settings.apFcIndicator, "AP/FC switch accepts touch");
  ImGui::SetScrollY(&scrollWindow("/##settingsOptions"), languageRowHeight);
  app.runFor(.06);
  click(app, 632, 526);
  expect(app.state().settings.particleDetail == ParticleDetail::Less,
         "reduced particle option accepts mouse input");
  auto saved = ViewerSettings::load(settingsFile);
  expect(!saved.apFcIndicator && saved.particleDetail == ParticleDetail::Less,
         "display options persist together");
  expect(!saved.showMeasureGuides, "measure guides start off");
  app.state().settings.showMeasureGuides = true;
  app.saveSettings();
  expect(ViewerSettings::load(settingsFile).showMeasureGuides,
         "the measure guide preference survives saving and loading");
  click(app, 1030, 526, true);
  expect(app.state().settings.particleDetail == ParticleDetail::Off,
         "particle off option accepts touch");
  click(app, 1135, 654);
  saved = ViewerSettings::load(settingsFile);
  expect(saved.apFcIndicator && saved.particleDetail == ParticleDetail::More,
         "restore defaults resets both display options");
  expect(saved.chainCenterPattern, "Chain center artwork is enabled by default");
  expect(!saved.showMeasureGuides, "restore defaults turns measure guides off");
  SDL_Event motion{};
  motion.type = SDL_EVENT_MOUSE_MOTION;
  motion.motion.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  motion.motion.x = 800;
  motion.motion.y = 450;
  SDL_PushEvent(&motion);
  app.runFor(.06);
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.windowID =
      SDL_GetWindowID(SDL_GetRenderWindow(app.state().render.handle()));
  wheel.wheel.y = -16;
  SDL_PushEvent(&wheel);
  app.runFor(.2);
  click(app, 300, 492, true);
  const float hitVolume = app.state().settings.hitSoundVolume;
  expect(hitVolume > .15f && hitVolume < .3f,
         "sound volume slider accepts touch after scrolling");
  expect(std::abs(ViewerSettings::load(settingsFile).hitSoundVolume -
                  hitVolume) < .001f,
         "sound volume is saved independently");
  expect(app.state().settings.gameOptions.preferClosestTapInLane,
         "nearest Tap priority starts enabled");
  click(app, 930, 126, true);
  saved = ViewerSettings::load(settingsFile);
  expect(!app.state().settings.gameOptions.preferClosestTapInLane &&
             !saved.gameOptions.preferClosestTapInLane,
         "nearest Tap priority can be turned off and saved");
  click(app, 335, 256, true);
  saved = ViewerSettings::load(settingsFile);
  expect(app.state().settings.gameOptions.preferBottomInOverlap &&
             saved.gameOptions.preferBottomInOverlap,
         "bottom priority can be enabled and saved");
  click(app, 1135, 654);
  saved = ViewerSettings::load(settingsFile);
  expect(saved.gameOptions.preferClosestTapInLane &&
             !saved.gameOptions.preferBottomInOverlap,
         "restore defaults resets Tap and bottom priority");
  auto &state = app.state();
  ImGui::NewFrame();
  const auto plain = ui::textPairY("An", 28, "Casual 3", 18, 650, 10,
                                   nullptr, ui::titleFont);
  const auto descender = ui::textPairY("Ag", 28, "Casual 3", 18, 650, 10,
                                       nullptr, ui::titleFont);
  ImGui::EndFrame();
  expect(plain == descender, "A descender leaves both text rows in place");
  FieldRenderer field;
  field.load(state.render);
  Chart chart;
  auto pulse = [&](Judgment judgment, bool enabled) {
    state.render.beginFrame(Color::rgb(0, 0, 0));
    field.draw(state.render, state.layout, chart, 0, judgment, enabled);
    const SDL_Rect area{640, 600, 1, 1};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(state.render.handle(), &area), SDL_DestroySurface);
    SDL_Color value;
    SDL_ReadSurfacePixel(surface.get(), 0, 0, &value.r, &value.g, &value.b,
                         &value.a);
    return std::array{value.r, value.g, value.b};
  };
  const auto original = pulse(Judgment::Perfect, true);
  expect(pulse(Judgment::Good, false) == original &&
             pulse(Judgment::Miss, false) == original,
         "disabled indicator keeps the original pulse after Good and Miss");
  const auto good = pulse(Judgment::Good, true),
             miss = pulse(Judgment::Miss, true);
  expect(good[1] > 0 && good[0] == 0 && good[2] == 0 &&
             miss == std::array<Uint8, 3>{0, 0, 0},
         "enabled indicator colors Good and suppresses Miss");

  NoteRenderer noteRenderer;
  noteRenderer.load(state.render, true);
  const std::array hold{Note{dnx::NoteId{0}, NoteType::Hold, 2, 2, 1, dnx::NoteId{1}},
                        Note{dnx::NoteId{1}, NoteType::Sub, 3, 2, 1}};
  const std::array<NoteJudgment, 2> pending{};
  const std::array<std::uint8_t, 2> highlight{1, 0};
  using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
  const auto renderNotes = [&](std::span<const Note> notes, NoteLayer layer,
                               bool chainCenterPattern,
                               std::span<const std::uint8_t> hints = {}) {
    state.render.beginFrame(Color::rgb(0, 0, 0));
    noteRenderer.draw(state.render, notes, NoteSide::Center, state.layout, 2,
                      .04f, .75f, 45, std::span(pending).first(notes.size()),
                      layer, 1, false, chainCenterPattern, hints);
    return Surface(SDL_RenderReadPixels(state.render.handle(), nullptr),
                   SDL_DestroySurface);
  };
  const auto regularHold = renderNotes(hold, NoteLayer::Hold, true);
  const auto chordHold = renderNotes(hold, NoteLayer::Hold, true, highlight);
  expect(bool(regularHold) && bool(chordHold), "Both Hold materials render");
  const float x =
      noteStart(hold.front(), NoteSide::Center, state.layout.pianoWidth());
  const float y = state.layout.pianoMovement().end.y;
  const float scale = state.render.logicalH() / 1080.f;
  const auto blueAt = [&](SDL_Surface *surface, float dx, float worldY) {
    SDL_Color color{};
    SDL_ReadSurfacePixel(surface, static_cast<int>((960 + x + dx) * scale),
                         static_cast<int>((540 - worldY) * scale), &color.r,
                         &color.g, &color.b, &color.a);
    return color.b;
  };
  const auto change = [&](float dx, float dy) {
    return blueAt(chordHold.get(), dx, y + dy) -
           blueAt(regularHold.get(), dx, y + dy);
  };
  const float width = noteWidth(hold.front(), NoteSide::Center,
                                state.layout.pianoWidth());
  expect(change(80, -15) > 0 && change(14, 38) > change(14, 152) &&
             change(14, 152) > 0 && change(width - 14, 38) > 0 &&
             change(14, 190) == 0 && change(80, 38) > change(80, 152) &&
             change(80, 152) > 0 && change(80, 190) == 0,
         "The Hold head, rails and fill whiten and fade along the start");

  const std::array chain{Note{dnx::NoteId{0}, NoteType::Chain, 2, 2, 1}};
  const auto decorated = renderNotes(chain, NoteLayer::Regular, true);
  const auto flat = renderNotes(chain, NoteLayer::Regular, false);
  expect(bool(decorated) && bool(flat), "Both Chain styles render");
  const float chainY = state.layout.pianoMovement().end.y;
  expect(blueAt(decorated.get(), width * .5f, chainY + 26) > 0 &&
             blueAt(flat.get(), width * .5f, chainY + 26) == 0 &&
             blueAt(flat.get(), width * .5f, chainY) > 0,
         "Plain Chain joins the center of the bar and omits the tall artwork");

  HitEffects effects;
  effects.load(state.render);
  const std::array notes{Note{dnx::NoteId{7}, NoteType::Hold, 1, 2, 2, dnx::NoteId{8}},
                         Note{dnx::NoteId{8}, NoteType::Sub, 3, 2, 2}};
  const std::array judgments{NoteJudgment{Judgment::Perfect, 1},
                             NoteJudgment{}};
  auto energy = [&](ParticleDetail detail, NoteSide side, RegionType region,
                    double now, HitEffectLayer layer) {
    state.render.beginFrame(Color::rgb(0, 0, 0));
    effects.draw(state.render, notes, side, region, state.layout, now, 2, 1,
                 judgments, layer, detail);
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(state.render.handle(), nullptr),
        SDL_DestroySurface);
    std::uint64_t sum = 0;
    for (int y = 0; y < surface->h; ++y) {
      for (int x = 0; x < surface->w; ++x) {
        SDL_Color pixel;
        SDL_ReadSurfacePixel(surface.get(), x, y, &pixel.r, &pixel.g, &pixel.b,
                             &pixel.a);
        sum += pixel.r + pixel.g + pixel.b;
      }
    }
    return sum;
  };
  for (auto side : {NoteSide::Center, NoteSide::Left, NoteSide::Right}) {
    for (auto region : {RegionType::Pad, RegionType::Mixer}) {
      for (double now : {1.05, 1.5}) {
        if (region == RegionType::Mixer && now > 1.1) {
          continue;
        }
        const auto more = energy(ParticleDetail::More, side, region, now,
                                 HitEffectLayer::Particles);
        const auto less = energy(ParticleDetail::Less, side, region, now,
                                 HitEffectLayer::Particles);
        const auto off = energy(ParticleDetail::Off, side, region, now,
                                HitEffectLayer::Particles);
        expect(more > less && less > 0 && off == 0,
               "all tracks reduce hit and sustained hold particles, or "
               "switch them off");
      }
      const auto flash = energy(ParticleDetail::More, side, region, 1.05,
                                HitEffectLayer::Flash);
      expect(flash > 0 && flash == energy(ParticleDetail::Off, side, region,
                                          1.05, HitEffectLayer::Flash),
             "particle settings preserve judgment flashes");
    }
  }
  auto backgroundPixel = [&](float transparency) {
    state.settings.gameplayBackgroundTransparency = transparency;
    app.runFor(.06);
    const SDL_Rect area{640, 180, 1, 1};
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_RenderReadPixels(state.render.handle(), &area), SDL_DestroySurface);
    SDL_Color value;
    SDL_ReadSurfacePixel(surface.get(), 0, 0, &value.r, &value.g, &value.b,
                         &value.a);
    return static_cast<int>(value.r) + value.g + value.b;
  };
  app.setStage(dnx::Stage::SongSelect);
  app.runFor(.1);
  expect(backgroundPixel(0) == backgroundPixel(1),
         "gameplay background setting leaves the selection background "
         "unchanged");
  expect(app.loadChartAt(sampleSong(app), 0),
         "one representative background chart loads");
  app.setStage(dnx::Stage::Gameplay);
  state.nowBars = -100;
  state.playing = false;
  app.runFor(.3);
  const int opaque = backgroundPixel(0), half = backgroundPixel(.5),
            transparent = backgroundPixel(1);
  expect(opaque > half && half > 0 && transparent == 0,
         "gameplay background fades continuously to black");

  state.settings.showMeasureGuides = true;
  state.chart.barPerMin = 45;
  state.chart.timeOffset = .25f;
  state.chart.notes = {{NoteId{0}, NoteType::Bar, .5f},
                       {NoteId{1}, NoteType::Tap, 3.f, 2, 1}};
  state.chart.notesLeft.clear();
  state.chart.notesRight.clear();
  state.chart.leftRegion = state.chart.rightRegion = RegionType::None;
  GameplayStage gameplay;
  gameplay.enter(state);
  const auto guideVisible = [&](double leadInRemaining) {
    state.playing = leadInRemaining == 0;
    state.render.beginFrame(Color::rgb(0, 0, 0));
    ImGui::NewFrame();
    gameplay.draw(state, leadInRemaining);
    ImGui::EndFrame();
    const SDL_Rect area{100, 100, 1, 300};
    const ImageSurface strip(SDL_RenderReadPixels(state.render.handle(), &area));
    expect(bool(strip), "the measure guide region can be read");
    for (int y = 0; y < strip->h; ++y) {
      SDL_Color color{};
      SDL_ReadSurfacePixel(strip.get(), 0, y, &color.r, &color.g, &color.b,
                           &color.a);
      if (color.r > 0) {
        return true;
      }
    }
    return false;
  };
  expect(!guideVisible(.2) && guideVisible(0),
         "measure guides first appear when the lead-in ends");

  app.shutdown();
  std::filesystem::remove(settingsFile);
  std::println("display settings, background, pulse and particle render "
               "checks passed");
  return;
}
