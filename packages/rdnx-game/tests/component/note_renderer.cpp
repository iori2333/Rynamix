#include "dnx/game/note_renderer.h"
#include "scene.h"
#include <format>

int testMain() {
  using namespace dnx;
  game::NoteRenderer renderer;
  test::Scene scene;
  auto &device = *scene.device;
  game::NoteVisuals visuals;
  const auto artwork = [&](int density) {
    const auto part = [&](int w, std::uint32_t rgba) {
      return scene.solid(w * density, 36 * density, rgba);
    };
    const game::NoteStrip strip{part(18, 0xff0000ff), part(1, 0x00ff00ff),
                                part(30, 0x0000ffff)};
    visuals.tap = visuals.chain = visuals.holdHead = visuals.holdChordHead =
        visuals.holdTail = strip;
    visuals.tapChord = {strip.left, strip.body, part(30, 0)};
    visuals.chainEmblem = scene.solid(60 * density, 54 * density, 0xffffffff);
    visuals.holdRails = visuals.holdChordRails = {strip.left, strip.right};
    visuals.holdPattern = visuals.holdChordFill = strip.body;
  };
  artwork(1);
  visuals.style = {.75f, 120, .75f, 65};
  const auto ramp = [](double duration, float start, float end) {
    render::AnimationTrack::Curve curve;
    curve.keys = {{0, start}, {duration, end}};
    return render::AnimationTrack(std::move(curve));
  };
  visuals.holding = {1, true, {{"color.g", ramp(1, .5f, 1)}}};
  visuals.holdMiss = {.5, false, {{"opacity", ramp(.5, 1, 0)}}};
  // Sample along the local width and travel axes at the judgment line.
  NoteSide side = NoteSide::Center;
  const auto draw = [&](NoteType type, float width, bool highlight = false,
                        bool emblem = true, bool held = false,
                        float end = .125f, double breakAge = 0,
                        double holdAge = 0, float time = 0) {
    const float start = 2.5f - width / 2;
    const std::array notes{Note{NoteId{1}, type, time, start, width, NoteId{2}},
                           Note{NoteId{2}, NoteType::Sub, end, start, width}};
    std::array<NoteJudgment, 2> judgments{};
    if (held)
      judgments[0] = {Judgment::Perfect, -holdAge / 2};
    if (breakAge > 0)
      judgments[1] = {Judgment::Miss, -breakAge / 2};
    const std::array<std::uint8_t, 2> highlights{
        static_cast<std::uint8_t>(highlight), 0};
    scene.clear();
    renderer.prepareLane(side, notes);
    renderer.draw(device.canvas(), visuals, notes, side, scene.layout, 0, .04f,
                  {2}, 30, judgments,
                  type == NoteType::Hold ? game::NoteLayer::Hold
                                         : game::NoteLayer::Regular,
                  1, emblem, highlights);
  };
  const auto sample = [&](float across, float along = 0) {
    const bool center = side == NoteSide::Center;
    const float right = scene.layout.sideLine.center.x - along;
    const float x = center                   ? canvas::centerX + across
                    : side == NoteSide::Left ? canvas::mirrorX(right)
                                             : right;
    const float y = center ? scene.layout.pianoLine.center.y - along
                           : canvas::centerY - across;
    return scene.pixel(x, y);
  };
  constexpr int red = 0xff0000, green = 0x00ff00, blue = 0x0000ff;
  draw(NoteType::Tap, 1);
  expect(sample(-141) == red && sample(-126) == green && sample(126) == blue &&
             sample(0, 14) == green && sample(0, 21) == 0,
         "unequal Tap caps and height follow texture sizes");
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
  draw(NoteType::Hold, 1, false, true, true, .125f, 0, 1.5);
  near(sample(0, 80) >> 8, 143, 3, "held pattern loops in seconds");
  expect(sample(-140, 80) == red && sample(0) == green,
         "held tint is confined to the pattern");
  draw(NoteType::Hold, 1, false, true, true, .125f, .25, 1.25);
  near(sample(0, 80) >> 8, 48, 3,
       "a broken Hold freezes its pattern before fading the whole strip");
  draw(NoteType::Hold, 1, true, true, false, .001f);
  expect(sample(0, 44) == green && sample(0, 59) == 0,
         "short Holds use the actual head and tail extents");
  draw(NoteType::Hold, 1, false, true, true, .125f, .5, 1.5);
  expect(sample(0, 80) == 0, "Hold miss ends at half a second");
  // Use different ramps so a swapped lane animation changes the pixel.
  visuals.sideTap = {1, false, {{"opacity", ramp(1, .2f, 1)}}};
  visuals.sideChain = {1, false, {{"opacity", ramp(1, 0, 1)}}};
  visuals.sideHold = {1, false, {{"opacity", ramp(1, .6f, 1)}}};
  visuals.exit = {1, false, {{"opacity", ramp(1, 1, 0)}}};
  for (auto lane : {NoteSide::Left, NoteSide::Right}) {
    side = lane;
    const auto path = scene.layout.movement(side, {2});
    const auto greenAt = [&](NoteType type, float time) {
      draw(type, 1, false, false, false, .5f, 0, 0, time);
      const float offset = path.end.x - path.at(time, 0, .04).x;
      // The leading half of a Hold head has no tiled pattern behind it.
      return sample(0, (side == NoteSide::Left ? -offset : offset) - 8) >> 8;
    };
    near(greenAt(NoteType::Tap, .375f), 102, 3, "side Tap approach");
    near(greenAt(NoteType::Chain, .375f), 64, 3, "side Chain approach");
    near(greenAt(NoteType::Hold, .375f), 179, 3, "side Hold approach");
    near(greenAt(NoteType::Tap, -.125f), 191, 3, "side Tap exit");
  }
  // A fractional presentation scale exposes seams hidden at the logical size.
  {
    const auto target = device.createTarget({1366, 768});
    render::Device::Target scope(device, target);
    for (auto lane : noteSides) {
      side = lane;
      const bool center = side == NoteSide::Center;
      const auto path = scene.layout.movement(side, {2});
      const float distance = (center ? path.end.y - path.start.y
                                     : std::abs(path.end.x - path.start.x)) /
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
  }

  side = NoteSide::Center;
  const auto missGreen = [&](double age) {
    draw(NoteType::Hold, 1, false, true, true, .125f, age, age + .5);
    return sample(0, -8) >> 8;
  };
  visuals.holdMiss = {.25, false, {{"opacity", test::constant(1)}}};
  expect(missGreen(.2) == 255 && missGreen(.25) == 0,
         "a short Hold miss ends at the declared duration");
  visuals.holdMiss = {2, false, {{"opacity", ramp(2, 1, 0)}}};
  near(missGreen(.75), 159, 3, "a long Hold miss keeps its original timeline");
  expect(missGreen(1) == 0, "the system cuts off Hold miss at one second");

  // Make every fixed part larger than the available note width.
  artwork(10);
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
  return 0;
}
