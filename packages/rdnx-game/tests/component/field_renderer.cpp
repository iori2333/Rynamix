#include <dnx/game/playfield_renderer.h>
#include "scene.h"

int testMain() {
  test::Scene scene;
  auto &canvasOut = scene.device->canvas();
  using namespace dnx;
  const auto timing = scrollTiming(1, 30);
  const auto bottom = game::field::movement(NoteSide::Center, timing);
  const auto left = game::field::movement(NoteSide::Left, timing);
  const auto right = game::field::movement(NoteSide::Right, timing);
  expect(bottom.start.y == -10 && bottom.end.y == 940 &&
             bottom.exit.y == 1090 && left.start.x == 960 &&
             left.end.x == 110 && left.exit.x == -20 && right.start.x == 960 &&
             right.end.x == 1810 && right.exit.x == 1940,
         "all three paths use absolute top-left canvas coordinates");

  game::FieldRenderer field;
  game::FieldVisuals fieldVisuals;
  fieldVisuals.pianoLine = scene.solid(8, 60, 0x00ff0080);
  fieldVisuals.sideLine = scene.texture(8, 48, [](int, int y) {
    return y >= 16 && y < 32 ? 0x0000ffffu : 0xffff00ffu;
  });
  fieldVisuals.edges = {928, 1802};
  fieldVisuals.sliderFrame = scene.texture(
      20, 20, [](int x, int) { return x < 10 ? 0xff0000ffu : 0x0000ffffu; });
  fieldVisuals.sliderBody = scene.solid(20, 20, 0x00ff00ff);
  const auto edges = fieldVisuals.edges;
  const float x = game::field::sideX;
  Chart chart;
  chart.leftRegion = chart.rightRegion = RegionType::Mixer;
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, chart, game::SliderLayer::Frame,
                    {canvas::centerY, canvas::centerY});
  expect(scene.pixel(x - 22, 540) == 0xff0000 &&
             scene.pixel(canvas::mirrorX(x) + 22, 540) == 0xff0000 &&
             scene.pixel(x + 22, 540) == 0xff &&
             scene.pixel(canvas::mirrorX(x) - 22, 540) == 0xff,
         "slider frame uses its full canvas and mirrors on the left");
  field.drawSliders(canvasOut, fieldVisuals, chart, game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY});
  expect(scene.pixel(x - 35, 540) == 0xff00 &&
             scene.pixel(canvas::mirrorX(x), 540) == 0xff00,
         "slider body can cover the frame beyond the old crop");

  const auto drawField = [&] {
    canvasOut.clear({1, 1, 1, 1});
    field.draw(canvasOut, fieldVisuals, chart, 0, Judgment::Perfect);
  };
  drawField();

  for (const float wall : {canvas::mirrorX(x), x}) {
    expect(scene.pixel(wall, 540) == 0xff &&
               scene.pixel(wall + 16, 540) == 0xffff00,
           "the side core sits above its glow");
    expect(scene.pixel(wall, edges.pianoTop + 6) ==
                   scene.pixel(960, edges.pianoTop + 6) &&
               (scene.pixel(wall, edges.pianoTop - 6) & 0xff00) != 0 &&
               (scene.pixel(wall, edges.pianoTop - 6) & 0xff) != 0,
           "the piano glow covers the ends of both side lines");
  }

  chart.barPerMin = 30;
  chart.notesRight.push_back({NoteId{2}, NoteType::Tap, .25f, 2, 1});
  field.update(chart, 0, 0, 1);
  field.update(chart, .08, .16, 1);
  drawField();
  const auto blue = [&](float px, float py) {
    return scene.pixel(px, py) & 255;
  };
  expect(blue(x + 60, edges.pianoTop - 6) <
                 blue(canvas::mirrorX(x) - 60, edges.pianoTop - 6) &&
             blue(x + 60, edges.pianoTop + 6) ==
                 blue(canvas::mirrorX(x) - 60, edges.pianoTop + 6),
         "the side shade extends into the glow but stops above the core");

  expect(scene.pixel(x, 540) == 0, "a side cue dims the line with the shade");
  field.update(chart, .36, .56, 1);
  drawField();
  expect(scene.pixel(x, 540) == 0xff &&
             blue(x + 60, 540) == blue(canvas::mirrorX(x) - 60, 540),
         "three flashes end after 42 reference frames even across a long step");

  game::FieldVisuals palette;
  palette.apGlow = {0, 1, 1, 1};
  palette.fcGlow = {0, 1, 0, 1};
  palette.missGlow = {0, 0, 0, 1};
  const auto glow = [&](double bars, Judgment result, bool indicator = true) {
    canvasOut.clear({1, 1, 1, 1});
    field.draw(canvasOut, palette, Chart{}, bars, result, indicator);
    return scene.pixel(960, 938);
  };
  const int peak = glow(0, Judgment::Perfect);
  expect(scene.pixel(960, 690) == 0xffffff &&
             scene.pixel(960, 710) != 0xffffff && (peak & 0xffff) == 0xffff,
         "cyan beat glow begins above the judgment line");
  near(peak >> 16, 179, 2, "peak opacity is thirty percent");
  near(scene.pixel(960, 939) & 255, 71, 1,
       "shade starts one pixel above the line");
  near(scene.pixel(960, 1079) & 255, 71, 1, "shade covers the bottom edge");
  near(glow(.5, Judgment::Perfect) >> 16, 217, 2, "pulse halves at mid-bar");
  expect(glow(-.5, Judgment::Perfect) == glow(.5, Judgment::Perfect) &&
             glow(1, Judgment::Perfect) == peak,
         "pulse wraps in both directions");
  const int good = glow(0, Judgment::Good);
  expect((good & 0xff00) == 0xff00 && (good & 255) < 200 &&
             (glow(0, Judgment::Miss) & 0xffff) < 0xc800 &&
             glow(0, Judgment::Miss, false) == peak,
         "Good uses green, Miss uses black, disabling indicators keeps cyan");
  palette.apGlow = {1, 0, 0, .5f};
  palette.fcGlow = {0, 0, 1, 1};
  palette.missGlow = {1, 0, 0, 0};
  const int halfRed = glow(0, Judgment::Perfect);
  near(halfRed & 255, 217, 2, "theme alpha multiplies the beat envelope");
  expect((halfRed >> 16) == 255 && glow(0, Judgment::Miss, false) == halfRed &&
             glow(0, Judgment::Miss) == 0xffffff &&
             (glow(0, Judgment::Good) & 0xffff) < 0xc800,
         "each indicator state uses its own themed glow");

  game::NoteRenderer notes;
  chart.notes.push_back({NoteId{1}, NoteType::Bar, .25f, 0, 0});
  notes.prepareMeasureGuides(chart);
  scene.clear();
  notes.drawMeasureGuides(canvasOut, edges, chart, 0, {2}, 1);
  const float y = game::field::movement(NoteSide::Center, {2}).at(.25, 0, 0).y;
  expect(scene.pixel(edges.sideInnerX - 8, y) &&
             !scene.pixel(edges.sideInnerX + 8, y) &&
             scene.pixel((x + 960) / 2, edges.pianoTop - 8) &&
             !scene.pixel((x + 960) / 2, edges.pianoTop + 8),
         "measure guides stop at both themed line edges");

  // Automatic note-driven slider transitions in Auto mode: Pad -> Mixer -> Pad.
  Chart dynChart;
  dynChart.barPerMin = 30.f; // 2.0s per bar
  dynChart.leftRegion = RegionType::Auto;
  dynChart.rightRegion = RegionType::Auto;
  dynChart.notesRight = {
      {NoteId{0}, NoteType::Tap, 1.0f, 2.f, 1.f},
      {NoteId{1}, NoteType::Chain, 2.0f, 2.f, 1.f},
      {NoteId{2}, NoteType::Chain, 3.5f, 2.f, 1.f},
      {NoteId{3}, NoteType::Tap, 4.0f, 2.f, 1.f},
  };
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, dynChart, game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY}, 1.0, 1.f);
  expect(scene.pixel(x, 540) == 0,
         "no slider drawn while hitting preceding Pad Tap");
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, dynChart, game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY}, 1.85, 1.f);
  const int previewGreen = (scene.pixel(x + 20, 540) >> 8) & 0xff;
  expect(previewGreen > 0 && previewGreen < 255,
         "semi-transparent anticipation slider appears before Pad->Mixer");
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, dynChart, game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY}, 2.0, 1.f);
  expect(((scene.pixel(x, 540) >> 8) & 0xff) == 255,
         "slider becomes fully opaque by the first Mixer Chain");
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, dynChart, game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY}, 3.5, 1.f);
  expect(((scene.pixel(x, 540) >> 8) & 0xff) == 255,
         "slider stays opaque while hitting the last Mixer Chain");
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, dynChart, game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY}, 4.0, 1.f);
  expect(scene.pixel(x, 540) == 0,
         "slider has already exited before the arriving Pad Tap");
  return 0;
}
