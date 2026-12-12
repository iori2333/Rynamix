#include "dnx/game/field_renderer.h"
#include "dnx/game/note_renderer.h"
#include "scene.h"

int testMain() {
  test::Scene scene;
  auto &canvasOut = scene.device->canvas();
  using namespace dnx;
  const auto &layout = scene.layout;
  const auto timing = scrollTiming(1, 30);
  const auto bottom = layout.movement(NoteSide::Center, timing);
  const auto left = layout.movement(NoteSide::Left, timing);
  const auto right = layout.movement(NoteSide::Right, timing);
  expect(bottom.start.y == -10 && bottom.end.y == 940 &&
             bottom.exit.y == 1090 && left.start.x == 960 &&
             left.end.x == 110 && left.exit.x == -20 && right.start.x == 960 &&
             right.end.x == 1810 && right.exit.x == 1940,
         "all three paths use absolute top-left canvas coordinates");

  game::FieldRenderer field;
  game::FieldAnimations animations;
  animations.beat = {1, true, {{"pulse", test::constant(1)}}};
  animations.cue = {
      1, false, {{"line", test::constant(1)}, {"black", test::constant(1)}}};
  game::FieldVisuals fieldVisuals;
  fieldVisuals.pianoLine = scene.solid(8, 60, 0x00ff0080);
  fieldVisuals.sideLine = scene.texture(8, 48, [](int, int y) {
    return y >= 16 && y < 32 ? 0x0000ffffu : 0xffff00ffu;
  });
  fieldVisuals.sideRect = {{1810, 464}, {39, 928}};
  fieldVisuals.edges = {928, 1802};
  fieldVisuals.sliderFrame = scene.texture(
      20, 20, [](int x, int) { return x < 10 ? 0xff0000ffu : 0x0000ffffu; });
  fieldVisuals.sliderBody = scene.solid(20, 20, 0x00ff00ff);
  const auto edges = fieldVisuals.edges;
  const float x = layout.sideLine.center.x;
  Chart chart;
  chart.leftRegion = chart.rightRegion = RegionType::Mixer;
  scene.clear();
  field.drawSliders(canvasOut, fieldVisuals, layout, chart,
                    game::SliderLayer::Frame,
                    {canvas::centerY, canvas::centerY});
  expect(scene.pixel(x - 22, 540) == 0xff0000 &&
             scene.pixel(canvas::mirrorX(x) + 22, 540) == 0xff0000 &&
             scene.pixel(x + 22, 540) == 0xff &&
             scene.pixel(canvas::mirrorX(x) - 22, 540) == 0xff,
         "slider frame uses its full canvas and mirrors on the left");
  field.drawSliders(canvasOut, fieldVisuals, layout, chart,
                    game::SliderLayer::Body,
                    {canvas::centerY, canvas::centerY});
  expect(scene.pixel(x - 35, 540) == 0xff00 &&
             scene.pixel(canvas::mirrorX(x), 540) == 0xff00,
         "slider body can cover the frame beyond the old crop");

  const auto drawField = [&] {
    canvasOut.clear({1, 1, 1, 1});
    field.draw(canvasOut, fieldVisuals, animations, layout, chart, 0,
               Judgment::Perfect);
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

  game::NoteRenderer notes;
  chart.notes.push_back({NoteId{1}, NoteType::Bar, .25f, 0, 0});
  notes.prepareMeasureGuides(chart);
  scene.clear();
  notes.drawMeasureGuides(canvasOut, layout, edges, chart, 0, {2}, 1);
  const float y = layout.movement(NoteSide::Center, {2}).at(.25, 0, 0).y;
  expect(scene.pixel(edges.sideInnerX - 8, y) &&
             !scene.pixel(edges.sideInnerX + 8, y) &&
             scene.pixel((x + 960) / 2, edges.pianoTop - 8) &&
             !scene.pixel((x + 960) / 2, edges.pianoTop + 8),
         "measure guides stop at both themed line edges");
  return 0;
}
