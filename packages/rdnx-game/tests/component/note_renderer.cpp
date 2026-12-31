#include <format>

#include <dnx/game/playfield_renderer.h>
#include "scene.h"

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
    visuals.holdingPattern = strip.right;
  };
  artwork(1);
  visuals.style = {.75f, 120, .75f, 65};
  // Sample along the local width and travel axes at the judgment line.
  NoteSide side = NoteSide::Center;
  const auto draw = [&](NoteType type, float width, bool highlight = false,
                        bool emblem = true, bool held = false,
                        float end = .125f, double breakAge = 0,
                        float time = 0) {
    const float start = 2.5f - width / 2;
    const std::array notes{Note{NoteId{1}, type, time, start, width, NoteId{2}},
                           Note{NoteId{2}, NoteType::Sub, end, start, width}};
    std::array<NoteJudgment, 2> judgments{};
    if (held) {
      judgments[0] = {Judgment::Perfect, -breakAge / 2};
    }
    if (breakAge > 0) {
      judgments[1] = {Judgment::Miss, -breakAge / 2};
    }
    const std::array<std::uint8_t, 2> highlights{
        static_cast<std::uint8_t>(highlight), 0};
    scene.clear();
    renderer.prepareLane(side, notes);
    renderer.draw(device.canvas(), visuals, notes, side, 0, .04f, {2}, 30,
                  judgments,
                  type == NoteType::Hold ? game::NoteLayer::Hold
                                         : game::NoteLayer::Regular,
                  1, emblem, highlights);
  };
  const auto sample = [&](float across, float along = 0) {
    const bool center = side == NoteSide::Center;
    const float right = game::field::sideX - along;
    const float x = center                   ? canvas::centerX + across
                    : side == NoteSide::Left ? canvas::mirrorX(right)
                                             : right;
    const float y =
        center ? game::field::pianoY - along : canvas::centerY - across;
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
  near(sample(0, 80), 191, 3,
       "holding replaces only the fill with the blue pattern at the same "
       "opacity");
  expect(sample(-140, 80) == red && sample(0) == green,
         "held note keeps its rails and head");
  draw(NoteType::Hold, 1, false, true, true, .125f, .25);
  near(sample(0, 80), 96, 3, "a broken Hold fades with the held pattern");
  draw(NoteType::Hold, 1, true, true, false, .001f);
  expect(sample(0, 44) == green && sample(0, 59) == 0,
         "short Holds use the actual head and tail extents");
  draw(NoteType::Hold, 1, false, true, true, .125f, .5);
  expect(sample(0, 80) == 0, "Hold miss ends at half a second");

  for (auto lane : {NoteSide::Left, NoteSide::Right}) {
    side = lane;
    const auto path = game::field::movement(side, {2});
    const auto greenAt = [&](NoteType type, float time) {
      draw(type, 1, false, false, false, .5f, 0, time);
      const float offset = path.end.x - path.at(time, 0, .04).x;
      // The leading half of a Hold head has no tiled pattern behind it.
      return sample(0, (side == NoteSide::Left ? -offset : offset) - 8) >> 8;
    };
    near(greenAt(NoteType::Tap, .375f), 153, 3, "side Tap approach");
    near(greenAt(NoteType::Chain, .375f), 128, 3, "side Chain approach");
    near(greenAt(NoteType::Hold, .375f), 153, 3, "side Hold approach");
    near(greenAt(NoteType::Tap, -.125f), 191, 3, "side Tap exit");
  }

  const auto sampleFrom = [&](const test::Scene::Snapshot &shot, float across,
                              float along = 0) {
    const bool center = side == NoteSide::Center;
    const float right = game::field::sideX - along;
    const float x = center                   ? canvas::centerX + across
                    : side == NoteSide::Left ? canvas::mirrorX(right)
                                             : right;
    const float y =
        center ? game::field::pianoY - along : canvas::centerY - across;
    return shot.pixel(x, y);
  };

  // A fractional presentation scale exposes seams hidden at the logical size.
  {
    const auto target = device.createTarget({1366, 768});
    render::Device::Target scope(device, target);

    for (auto lane : noteSides) {
      side = lane;
      const bool center = side == NoteSide::Center;
      const auto path = game::field::movement(side, {2});
      const float distance = (center ? path.end.y - path.start.y
                                     : std::abs(path.end.x - path.start.x)) /
                             2;

      for (const float width : {.38f, 1.033f}) {
        const float half = width * (center ? 150 : 72);
        for (auto type : {NoteType::Tap, NoteType::Chain, NoteType::Hold}) {
          const bool hold = type == NoteType::Hold;
          draw(type, width, hold, true, false, .25f);
          const auto shot = scene.capture();
          for (float x = -half + 4; x < half - 4; x += 1.f) {
            expect(sampleFrom(shot, x) != 0, "fractional-scale strip join");
            if (hold) {
              expect(sampleFrom(shot, x, distance) != 0,
                     "fractional-scale Hold tail");
            }
          }
          if (hold && half > 60) {
            for (float y = 2; y < distance - 2; y += 1.f) {
              expect((sampleFrom(shot, -half + 5, y) & red) &&
                         (sampleFrom(shot, half - 5, y) & blue) &&
                         sampleFrom(shot, 0, y),
                     "continuous Hold rails, accent and tiled fill");
            }
          }
        }
      }
    }
  }

  side = NoteSide::Center;
  const auto missGreen = [&](double age) {
    draw(NoteType::Hold, 1, false, true, true, .125f, age);
    return sample(0, -8) >> 8;
  };
  near(missGreen(.25), 128, 3, "the whole Hold fades linearly after a miss");
  expect(missGreen(.5) == 0, "Hold miss always ends at half a second");

  // Make every fixed part larger than the available note width.
  artwork(10);

  for (auto lane : noteSides) {
    side = lane;

    for (auto type : {NoteType::Tap, NoteType::Chain, NoteType::Hold}) {
      for (const float width : {.5f, .1f}) {
        draw(type, width, true);
        const auto shot = scene.capture();
        const float half = width * (lane == NoteSide::Center ? 150 : 72);
        expect(sampleFrom(shot, -half - 4) == 0 &&
                   sampleFrom(shot, half + 4) == 0 && sampleFrom(shot, 0) != 0,
               "oversized artwork stays within the chart width on every lane");
        for (float x = -half + 3; x <= half - 3; x += 1) {
          expect(sampleFrom(shot, x) != 0,
                 std::format("gap in lane {} type {} at {}/{}", int(lane),
                             int(type), x, width));
        }
      }
    }
  }

  // Chord-highlighted notes draw above overlapping plain notes regardless of
  // chart order, both in Regular and Hold layers.
  {
    artwork(1);
    const auto chordBody = scene.solid(1, 36, 0xffff00ff);
    visuals.tapChord = {chordBody, chordBody, chordBody};
    visuals.holdChordHead = {chordBody, chordBody, chordBody};
    side = NoteSide::Center;

    const std::array regularNotes{
        Note{NoteId{1}, NoteType::Tap, 0, 2.f, 1.f},
        Note{NoteId{2}, NoteType::Tap, 0, 2.f, 1.f},
        Note{NoteId{3}, NoteType::Chain, 0, 2.f, 1.f},
    };
    const std::array<NoteJudgment, 3> regularJudgments{};
    const std::array<std::uint8_t, 3> regularHighlights{1, 0, 0};
    scene.clear();
    renderer.prepareLane(side, regularNotes, regularHighlights);
    renderer.draw(device.canvas(), visuals, regularNotes, side, 0, .04f, {2},
                  30, regularJudgments, game::NoteLayer::Regular, 1, false,
                  regularHighlights);
    expect(sample(0) == 0xffff00,
           "chord Tap renders above later overlapping plain Tap and Chain");

    const std::array holdNotes{
        Note{NoteId{1}, NoteType::Hold, 0, 2.f, 1.f, NoteId{2}},
        Note{NoteId{2}, NoteType::Sub, .25f, 2.f, 1.f},
        Note{NoteId{3}, NoteType::Hold, 0, 2.f, 1.f, NoteId{4}},
        Note{NoteId{4}, NoteType::Sub, .25f, 2.f, 1.f},
    };
    const std::array<NoteJudgment, 4> holdJudgments{};
    const std::array<std::uint8_t, 4> holdHighlights{1, 0, 0, 0};
    scene.clear();
    renderer.prepareLane(side, holdNotes, holdHighlights);
    renderer.draw(device.canvas(), visuals, holdNotes, side, 0, .04f, {2}, 30,
                  holdJudgments, game::NoteLayer::Hold, 1, false,
                  holdHighlights);
    expect(sample(0) == 0xffff00,
           "chord Hold renders above later overlapping plain Hold");
  }

  // Stacked overlapping Hold bodies cap alpha-blend overdraw to at most 2
  // pattern layers (and 1 chord-fill layer) while prioritizing held Holds.
  {
    artwork(1);
    visuals.style = {.75f, 120, .25f, 65};
    side = NoteSide::Center;

    std::vector<Note> stacked;
    std::vector<NoteJudgment> stackedJudgments;
    std::vector<std::uint8_t> stackedHighlights;
    constexpr int count = 16;
    for (int i = 0; i < count; ++i) {
      const auto headId = NoteId{i * 2 + 1};
      const auto tailId = NoteId{i * 2 + 2};
      stacked.push_back({headId, NoteType::Hold, 0, 2.f, 1.f, tailId});
      stacked.push_back({tailId, NoteType::Sub, .25f, 2.f, 1.f});
      stackedJudgments.push_back({});
      stackedJudgments.push_back({});
      stackedHighlights.push_back(0);
      stackedHighlights.push_back(0);
    }
    scene.clear();
    renderer.prepareLane(side, stacked, stackedHighlights);
    renderer.draw(device.canvas(), visuals, stacked, side, 0, .04f, {2}, 30,
                  stackedJudgments, game::NoteLayer::Hold, 1, false,
                  stackedHighlights);
    // Two layers at alpha 0.25 composite to 1 - 0.75^2 = 0.4375 (~112/255),
    // whereas 16 unclipped layers would saturate near 252/255.
    const int green = (sample(0, 80) >> 8) & 255;
    near(green, 112, 4,
         "stacked Hold patterns cap pixel overdraw to two layers");

    // Marking one stacked Hold as held prioritizes HoldingPattern (blue).
    stackedJudgments[0] = {Judgment::Perfect, 0};
    scene.clear();
    renderer.draw(device.canvas(), visuals, stacked, side, 0, .04f, {2}, 30,
                  stackedJudgments, game::NoteLayer::Hold, 1, false,
                  stackedHighlights);
    expect((sample(0, 80) & 255) >= 60,
           "held Hold pattern is prioritized within the overlap cap");
  }

  // Hold heads/tails with translucent inner margins extend the Hold pattern
  // seamlessly behind those margins (especially visible when held) without
  // leaking past the opaque bar.
  {
    artwork(1);
    visuals.style = {.75f, 120, .75f, 65};
    visuals.holdHeadFillInset = 12;
    visuals.holdTailFillInset = 6;
    const auto transparent = scene.solid(1, 36, 0x00000000);
    visuals.holdHead = {transparent, transparent, transparent};
    visuals.holdTail = {transparent, transparent, transparent};
    side = NoteSide::Center;

    draw(NoteType::Hold, 1, false, true, true);
    // railStart = 18; with headFillInset = 12, HoldingPattern (blue) extends
    // down to localY = -6 (along = 6) and stops before localY = 0 (along = 0).
    expect((sample(0, 10) & 255) > 150,
           "held pattern fills the translucent inner glow above the Hold head");
    expect((sample(0, 2) & 255) == 0,
           "held pattern stops at the opaque Hold head edge");

    // When a held Hold shrinks so tail and head overlap, clipping both strips
    // at a shared seam prevents double-blended outer side glows.
    const auto glowCap = scene.solid(18, 36, 0xff000080);
    visuals.holdHead = {glowCap, transparent, glowCap};
    visuals.holdTail = {glowCap, transparent, glowCap};
    // end = .008 => distance ~ 15px < railStart(18) + tailInset(9) = 27px
    draw(NoteType::Hold, 1, false, true, true, .008f);
    const int sideGlow = (sample(-141, 10) >> 16) & 255;
    near(sideGlow, 128, 3,
         "overlapping short held Hold clips tail/head glow without doubling");
  }

  return 0;
}
