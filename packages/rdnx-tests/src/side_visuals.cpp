#include "dnx/field_renderer.h"
#include "dnx/note_renderer.h"
#include "dnx/resources.h"
#include "dnx/side_cue.h"
#include <cmath>
#include <print>
#include <stdexcept>

void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
int main() try {
  using namespace dnx;
  const std::array indexed{Note{NoteId{0}}, Note{NoteId{1}}, Note{NoteId{2}}};
  const std::span<const Note> indexedSpan(indexed);
  expect(findNoteById(indexedSpan, NoteId{2}) == indexedSpan.begin() + 2,
         "native note IDs resolve directly to their indices");
  const std::array reordered{Note{NoteId{20}}, Note{NoteId{2}}, Note{NoteId{7}}};
  const std::span<const Note> reorderedSpan(reordered);
  expect(findNoteById(reorderedSpan, NoteId{2}) == reorderedSpan.begin() + 1 &&
             findNoteById(reorderedSpan, NoteId{20}) == reorderedSpan.begin() &&
             findNoteById(reorderedSpan, noNote) == reorderedSpan.end() &&
             findNoteById(reorderedSpan, NoteId{99}) == reorderedSpan.end(),
         "imported and reordered IDs retain lookup and missing-ID behavior");
  SideCueAnimation animation;
  animation.load(gameAssets / "data/hud" / "side_cue.json");
  expect(animation.frame(.1).line == 1 && !animation.frame(.1).black,
         "warning starts with the line on and outer shade off");
  expect(animation.frame(.12).line == 0 && animation.frame(.12).black,
         "original stepped clip toggles line and shade after seven frames");
  expect(animation.frame(.24).line == 1 && !animation.frame(.24).black,
         "original clip flashes back on after fourteen frames");
  expect(animation.frame(1).line == 1 && !animation.frame(1).black,
         "warning finishes without residual dimming");
  const std::array notes{Note{dnx::NoteId{0}, NoteType::Hold, 4, 2, 2, dnx::NoteId{1}},
                         Note{dnx::NoteId{1}, NoteType::Sub, 5, 2, 2},
                         Note{dnx::NoteId{2}, NoteType::Tap, 8, 2, 2}};
  SideCue cue;
  cue.reset(notes, 0, .5);
  cue.update(notes, 2.5, 0, .5);
  cue.update(notes, 2.6, .12, .5);
  expect(cue.frame(animation).line == 1,
         "warning waits for the original lead plus one-bar boundary");
  cue.update(notes, 2.72, .12, .5);
  expect(cue.frame(animation).line == 0,
         "a silent track starts its warning before the next note spawns");
  cue.update(notes, 3.5, .78, .5);
  cue.update(notes, 4.5, 1, .5);
  cue.update(notes, 4.62, .12, .5);
  expect(cue.frame(animation).line == 1,
         "hold release does not trigger another warning");
  cue.update(notes, 6.6, 1.98, .5);
  cue.update(notes, 6.72, .12, .5);
  expect(cue.frame(animation).line == 0,
         "a later quiet gap produces a new warning");
  expect(SDL_Init(SDL_INIT_VIDEO), "video runtime initializes");
  Renderer renderer;
  expect(renderer.init(
             SDL_CreateWindow("side visuals", 1280, 720, SDL_WINDOW_HIDDEN),
             1280, 720),
         "renderer initializes");
  {
    Layout layout;
    layout.load(gameAssets / "data/hud/layout.json");
    NoteRenderer draw;
    draw.load(renderer);
    ViewerSettings settings;
    settings.scrollSpeed = 1;
    const std::array hold{Note{dnx::NoteId{0}, NoteType::Hold, 2, 2, 2, dnx::NoteId{1}},
                          Note{dnx::NoteId{1}, NoteType::Sub, 5, 2, 2}};
    std::array<NoteJudgment, 2> judgments{};
    auto energy = [&](NoteSide side, double now, double rate = 1) {
      renderer.beginFrame(Color::rgb(0, 0, 0));
      draw.draw(renderer, hold, side, layout, now, .0390625f,
                normalizedDropSpeed(settings.scrollSpeed, 45), 45, judgments,
                NoteLayer::Hold, rate, false, true, {});
      std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
          SDL_RenderReadPixels(renderer.handle(), nullptr), SDL_DestroySurface);
      double sum = 0;
      for (int y = 0; y < surface->h; ++y) {
        for (int x = 0; x < surface->w; ++x) {
          SDL_Color pixel;
          SDL_ReadSurfacePixel(surface.get(), x, y, &pixel.r, &pixel.g,
                               &pixel.b, &pixel.a);
          sum += pixel.r + pixel.g + pixel.b;
        }
      }
      return sum;
    };
    for (auto side : {NoteSide::Left, NoteSide::Right}) {
      const auto initial = energy(side, 1.5), entering = energy(side, 1.625),
                 visible = energy(side, 1.875);
      expect(initial > 0 && initial < entering && entering < visible,
             "both side hold frames and fill fade in");
      judgments[0] = {Judgment::Miss, 2.5};
      const auto full = energy(side, 2.5);
      judgments[0].time = 2.3125;
      const auto half = energy(side, 2.5);
      expect(full > 0 && half / full > .45 && half / full < .55,
             "Miss halves the entire hold opacity after a quarter second");
      judgments[0].time = 2.125;
      expect(energy(side, 2.5) == 0,
             "Miss clears the entire hold after half a second");
      judgments[0].time = 2.125;
      expect(energy(side, 2.5, 2) > 0, "hold fade duration remains half a real "
                                       "second at double playback rate");
      judgments[0] = {Judgment::Perfect, 2};
      judgments[1] = {Judgment::Miss, 5.15625};
      expect(energy(side, 5.3) > 0,
             "a missed hold release remains visible while its fade runs");
      judgments = {};
    }
    Chart measureChart;
    measureChart.notes = {{NoteId{0}, NoteType::Tap, 3}};
    measureChart.leftRegion = RegionType::Pad;
    measureChart.rightRegion = RegionType::Mixer;
    auto guidePixel = [&](double time, NoteSide side, int across,
                          bool accel = false) {
      constexpr double now = 1.75;
      const bool piano = side == NoteSide::Center;
      auto movement =
          piano ? layout.pianoMovement() : layout.sideMovement(false);
      movement.enterSpeed = 2;
      movement.accel = accel;
      const auto position = movement.at(time, now, 0);
      const float scale = renderer.logicalH() / 1080.f;
      const float x = side == NoteSide::Left ? -position.x : position.x;
      const SDL_Rect area = piano
                                ? SDL_Rect{across, int((540 - position.y) * scale) - 1, 1, 3}
                                : SDL_Rect{int((960 + x) * scale) - 1, across, 3, 1};
      renderer.beginFrame(Color::rgb(0, 0, 0));
      draw.drawMeasureGuides(renderer, layout, measureChart, now, 1, accel,
                            measureChart.lastNoteTime());
      const ImageSurface surface(SDL_RenderReadPixels(renderer.handle(), &area));
      expect(bool(surface), "the measure guide region can be read");
      Uint8 brightness = 0;
      for (int i = 0; i < 3; ++i) {
        SDL_Color color{};
        SDL_ReadSurfacePixel(surface.get(), piano ? 0 : i, piano ? i : 0,
                             &color.r, &color.g, &color.b, &color.a);
        brightness = std::max(brightness, color.r);
      }
      return brightness;
    };
    draw.prepareMeasureGuides(measureChart);
    expect(guidePixel(2, NoteSide::Center, 76) >= 120 &&
               guidePixel(2, NoteSide::Center, 1203, true) >= 120 &&
               guidePixel(2, NoteSide::Center, 72) == 0 &&
               guidePixel(2, NoteSide::Center, 1207, true) == 0,
           "piano guides reach the visible side lines on both rails");
    expect(guidePixel(2, NoteSide::Left, 2) >= 120 &&
               guidePixel(2, NoteSide::Right, 620, true) >= 120 &&
               guidePixel(2, NoteSide::Right, 650) == 0,
           "side guides follow notes from the screen top to the piano line");
    measureChart.rightRegion = RegionType::None;
    expect(guidePixel(2, NoteSide::Right, 200) == 0 &&
               guidePixel(2, NoteSide::Left, 200) >= 120 &&
               guidePixel(2, NoteSide::Center, 1278, true) >= 120,
           "only enabled side lanes display guides");
    measureChart.notesLeft = {{NoteId{0}, NoteType::Bar, 2.125f},
                              {NoteId{1}, NoteType::Bar, 4}};
    draw.prepareMeasureGuides(measureChart);
    const auto authored = guidePixel(2.125, NoteSide::Center, 640);
    expect(authored > 0 && guidePixel(2, NoteSide::Center, 640) == 0 &&
               measureChart.lastNoteTime() == 3,
           "authored guides replace generated guides and stay outside note timing");
    measureChart.notesRight = {{NoteId{0}, NoteType::Bar, 2.125f}};
    draw.prepareMeasureGuides(measureChart);
    expect(guidePixel(2.125, NoteSide::Center, 640) == authored,
           "shared markers from multiple tracks draw one guide");

    FieldRenderer field;
    field.load(renderer);
    Chart chart;
    chart.barPerMin = 45;
    chart.leftRegion = RegionType::Pad;
    chart.rightRegion = RegionType::Mixer;
    chart.notesLeft = {notes[0]};
    chart.notesRight = {{dnx::NoteId{2}, NoteType::Chain, 4, 2, 2}};
    field.seek(chart, 0, settings);
    auto pixel = [&](int x, int y = 300) {
      const SDL_Rect area{x, y, 1, 1};
      std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
          SDL_RenderReadPixels(renderer.handle(), &area), SDL_DestroySurface);
      SDL_Color value;
      SDL_ReadSurfacePixel(surface.get(), 0, 0, &value.r, &value.g, &value.b,
                           &value.a);
      return value.r + value.g + value.b;
    };
    Chart centerOnly = chart;
    centerOnly.leftRegion = centerOnly.rightRegion = RegionType::None;
    auto junctionRow = [&](int y) {
      return std::array{pixel(20, y),   pixel(67, y),   pixel(73, y),
                        pixel(1206, y), pixel(1213, y), pixel(1240, y)};
    };
    auto checkJunctions = [&](double now) {
      // The piano core starts at y=624.34 on the 1280x720 canvas.
      const auto above = junctionRow(623);
      const auto edge = junctionRow(624);
      const auto below = junctionRow(626);
      renderer.beginFrame({80, 80, 80, 255});
      field.draw(renderer, layout, centerOnly, now, Judgment::Perfect);
      expect(above != junctionRow(623), "side visuals reach the piano line");
      expect(edge == junctionRow(624) && below == junctionRow(626),
             "side line glow and cue shade stop at the piano core's top edge");
    };
    field.update(chart, 2.6, 0, settings);
    renderer.beginFrame({80, 80, 80, 255});
    field.draw(renderer, layout, chart, 2.6, Judgment::Perfect);
    const auto lit = pixel(1207), outside = pixel(1240);
    checkJunctions(2.6);
    field.update(chart, 2.72, .12, settings);
    renderer.beginFrame({80, 80, 80, 255});
    field.draw(renderer, layout, chart, 2.72, Judgment::Perfect);
    expect(pixel(1207) < lit && pixel(1240) < outside,
           "Mixer warning toggles both the line tint and outside shade");
    expect(pixel(73) < lit && pixel(20) < outside,
           "Pad warning mirrors the same line and shade animation");
    checkJunctions(2.72);
  }
  renderer.shutdown();
  SDL_Quit();
  std::println(
      "side hold opacity and original warning animation checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "side visual check failed: {}", error.what());
  return 1;
}
