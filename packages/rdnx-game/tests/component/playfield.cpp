#include "dnx/game/playfield_renderer.h"
#include "dnx/render/device.h"
#include "dnx/tests/test.h"
#include <array>
#include <utility>

int testMain() {
  using namespace dnx;
  auto device = render::Device::offscreen({1920, 1080}, {1920, 1080});
  expect(device != nullptr, "offscreen playfield device");
  auto solid = [&](std::uint8_t red, std::uint8_t green) {
    std::array<std::uint8_t, 4 * 8 * 4> pixels{};
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
      pixels[i] = red;
      pixels[i + 1] = green;
      pixels[i + 3] = 255;
    }
    return device->upload({4, 8}, pixels);
  };
  auto red = solid(255, 0), green = solid(0, 255);
  game::FieldLayout layout{};
  layout.pianoWidth = 1500;
  layout.pianoLine = {{960, 900}, {1920, 8}};
  layout.pianoTravel = {0, 1080};
  layout.sideLine = {{1710, 450}, {8, 900}};
  game::FieldAnimations animations;
  render::AnimationTrack::Curve pulse;
  pulse.constant = 1;
  animations.beat = render::AnimationClip(
      1, true, {{"pulse", render::AnimationTrack(std::move(pulse))}});
  game::PlayfieldVisuals visuals;
  visuals.field.pianoLine = red.view();
  visuals.notes.tap = {red.view(), green.view(), red.view()};
  Chart chart;
  chart.barPerMin = 90;
  chart.notes = {{NoteId{0}, NoteType::Tap, .5f, 2, 1}};
  game::Session session({std::move(chart), {.04f, .1f, .16f}});
  game::StartInfo info{};
  info.pianoWidth = layout.pianoWidth;
  session.start(info);
  game::PlayfieldRenderer playfield;
  playfield.prepare(session.chart(), false);
  const render::LayeredClip clip;
  auto draw = [&] {
    device->canvas().clear({0, 0, 0, 1});
    playfield.seek(session, 1);
    playfield.draw(device->canvas(), session, layout, visuals, animations,
                   {clip, clip, clip}, {});
  };
  draw();
  near(device->readPixel(960, 450).g, 1, .01, "tap halfway down the lane");
  near(device->readPixel(811, 450).r, 1, .01,
       "left cap starts at chart position");
  near(device->readPixel(960, 900).r, 1, .01, "judgment line under the note");
  session.seek(.5);
  draw();
  near(device->readPixel(960, 900).g, 1, .01,
       "tap drawn above the judgment line");
  near(device->readPixel(960, 450).g, 0, .01,
       "seek does not retain old note position");
  // Skip one whole future block and draw a note from the next block, without
  // assuming that the source chart has been sorted by time.
  Chart next;
  next.barPerMin = 90;
  for (int i = 0; i < 64; ++i)
    next.notes.push_back({NoteId{i}, NoteType::Tap, 50, 2, 1});
  next.notes.push_back({NoteId{64}, NoteType::Tap, .25f, 2, 1});
  session = game::Session({std::move(next), {.04f, .1f, .16f}});
  info.initialHealth = 875;
  session.start(info);
  playfield.prepare(session.chart(), false);
  draw();
  near(device->readPixel(960, 675).g, 1, .01,
       "next chart rebuilds the visible note index");
  expect(session.judgments().health().current == 875,
         "drawing preserves carried rank health");
  green = {};
  expect(!visuals.notes.tap.body.valid(), "game does not own theme textures");
  return 0;
}
