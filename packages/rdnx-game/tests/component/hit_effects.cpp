#include <dnx/game/playfield_renderer.h>
#include "scene.h"

namespace {
using namespace dnx;

void flashes(test::Scene &scene) {
  game::HitEffects effects;
  game::HitVisuals hits;
  auto &flash = hits.flash;
  flash.clip = {
      .15,
      false,
      {{"scaleX", test::constant(1)}, {"opacity", test::constant(1)}}};
  flash.pivot = {.5f, 1};
  flash.referenceWidth = 300;
  flash.padYOffset = -150;

  for (int i = 0; i < 3; i++) {
    const auto color = (0xff000000u >> (8 * i)) | 255;
    const auto offset = -40.f * (i + 1);
    flash.sprites[i] = {scene.solid(1, 1, color), {40, 20}, offset, offset};
  }

  hits.mixerFlash.clip = flash.clip;
  hits.mixerFlash.pivot = {.25f, .5f};
  hits.mixerFlash.sprites.fill({scene.solid(1, 1, 0xffffffff), {60, 40}});
  const std::array notes{Note{NoteId{1}, NoteType::Tap, 0, 1.5f, 2}};
  const float x = game::field::sideX;
  const float y = game::field::pianoY;
  const auto draw = [&](NoteSide side, Judgment judgment,
                        std::optional<float> mixerY = std::nullopt,
                        double age = .1) {
    const std::array judgments{NoteJudgment{judgment, 0}};
    scene.clear();
    effects.draw(scene.device->canvas(), hits, notes, side, mixerY, age, 1, 1,
                 judgments, game::HitEffectLayer::Flash, ParticleDetail::Off);
  };

  for (auto result : {Judgment::Perfect, Judgment::Good, Judgment::Miss}) {
    const int i = static_cast<int>(result);
    const int color = 0xff0000 >> (8 * i);
    const float offset = 40.f * (i + 1) + 10;
    draw(NoteSide::Center, result);
    expect(scene.pixel(994, y - offset) == color &&
               scene.pixel(1006, y - offset) == 0,
           "flash uses judgment placement and note width");
    draw(NoteSide::Right, result);
    expect(scene.pixel(x - offset, 540) == color, "right pad flash");
    draw(NoteSide::Left, result);
    expect(scene.pixel(canvas::mirrorX(x) + offset, 540) == color,
           "left pad mirrors flash offsets");
  }

  draw(NoteSide::Center, Judgment::Perfect, std::nullopt, .15);
  expect(scene.pixel(994, y - 50) == 0, "expired flash is removed");

  for (auto side : {NoteSide::Left, NoteSide::Right}) {
    const float wall = side == NoteSide::Left ? canvas::mirrorX(x) : x;
    draw(side, Judgment::Perfect, 450, 0);
    expect(scene.pixel(wall, 420) == 0xffffff && !scene.pixel(wall, 480) &&
               !scene.pixel(wall, 540),
           "Mixer flash uses the slider pivot from the first frame");
    draw(side, Judgment::Perfect, 630, .1);
    expect(scene.pixel(wall, 600) == 0xffffff && !scene.pixel(wall, 420),
           "an active flash moves with the Mixer");
    draw(side, Judgment::Miss, 630);
    expect(!scene.pixel(wall, 600), "Mixer skips misses");
  }
}

void particles(test::Scene &scene) {
  game::HitEffects effects;
  game::HitVisuals hits;
  game::HitParticles emitter;
  emitter.texture = scene.solid(1, 1, 0xffffffff);
  auto &profile = emitter.profile;
  profile.maxLife = 1;
  profile.life = profile.sizeCurve = test::constant(1);
  profile.size = test::constant(18);
  profile.colorTracks.fill(test::constant(1));
  profile.startColor = {.06f, .06f, .06f, 1};
  profile.quaternion = {0, 0, 0, 1};
  profile.burst = 1;
  hits.mixer = emitter;
  profile.scaleWithWidth = true;
  profile.referenceWidth = 150;
  profile.burst = 2;
  hits.perfect[1] = emitter;
  profile.burst = 3;
  profile.position[0] = 10;
  hits.perfect[0] = emitter;

  profile.burst = 0;
  profile.releaseDuration = .25f;
  profile.hasVelocity = true;
  profile.velocity[0] = test::constant(80);
  profile.position[0] = 30;
  profile.offset = {20, 0};
  profile.emission = 4;
  hits.hold[0] = emitter;
  profile.position = {};
  profile.offset = {};
  profile.emission = 2;
  profile.scaleWithWidth = false;
  hits.hold[1] = emitter;
  std::array notes{Note{NoteId{1}, NoteType::Tap, 0, 1.5f, 2, NoteId{2}},
                   Note{NoteId{2}, NoteType::Sub, 2, 1.5f, 2}};
  Chart chart;
  chart.notes.assign(notes.begin(), notes.end());
  scene.device->canvas().clear({.25f, .5f, .75f, 1});
  const auto before = scene.pixel(0, 0);
  effects.prepare(scene.device->canvas(), chart, hits, ParticleDetail::More);
  expect(scene.pixel(0, 0) == before && scene.pixel(1, 1) == before,
         "warming particle buffers leaves the output unchanged");
  std::array<NoteJudgment, 2> judgments{NoteJudgment{Judgment::Perfect, 0},
                                        NoteJudgment{}};
  const auto draw = [&](NoteSide side, double age,
                        ParticleDetail detail = ParticleDetail::More,
                        std::optional<float> mixerY = std::nullopt) {
    scene.clear();
    effects.draw(scene.device->canvas(), hits, notes, side, mixerY, age, 1, 1,
                 judgments, game::HitEffectLayer::Particles, detail);
  };
  const float x = game::field::sideX, y = game::field::pianoY;
  const auto brightness = [&](float px, float py) {
    return scene.pixel(px, py) & 255;
  };
  draw(NoteSide::Right, .1, ParticleDetail::More, 630);
  const int one = brightness(x, 630);
  expect(one > 0 && one < 20 && !brightness(x, 540),
         "a fixed Mixer burst ignores note width and position");
  draw(NoteSide::Right, .2, ParticleDetail::More, 450);
  expect(brightness(x, 450) == one && !brightness(x, 630),
         "live particles follow the moving Mixer");
  draw(NoteSide::Left, .2, ParticleDetail::More, 630);
  expect(brightness(canvas::mirrorX(x), 630) == one,
         "the left Mixer mirrors the emitter horizontally");
  draw(NoteSide::Center, .1);
  expect(brightness(1000, y) == 6 * one && brightness(980, y) == 0,
         "burst position uses its own reference width, count uses chart width");
  draw(NoteSide::Left, .1);
  expect(brightness(canvas::mirrorX(x), 684) == 4 * one,
         "pad overrides burst and inherits width scaling");
  draw(NoteSide::Center, .1, ParticleDetail::Less);
  expect(brightness(1000, y) == 2 * one,
         "reduced detail samples every third particle");
  draw(NoteSide::Center, .1, ParticleDetail::Off);
  expect(brightness(1000, y) == 0, "particle detail off");
  judgments[0].result = Judgment::Good;
  notes[0].type = NoteType::Hold;
  draw(NoteSide::Center, .125);
  expect(brightness(1000, y) == 0 && brightness(1050, y) == one,
         "zero Good burst and Hold position scaled before the fixed offset");
  draw(NoteSide::Right, .5);
  expect(brightness(x + 40, 540) == one && brightness(x, 500) == 0,
         "pad emission and local velocity keep the supplied rotation");
  judgments[1] = {Judgment::Miss, .5};
  draw(NoteSide::Center, .7);
  expect(brightness(1096, y) > 0, "Hold continues after interruption");

  auto extra = hits.perfect[0].profile;
  extra.burst = 1;
  extra.position = {-10, 0, 0};
  hits.perfect[0].extraLayers.push_back({hits.perfect[0].texture, extra, 1});
  notes[0].type = NoteType::Tap;
  judgments[0] = {Judgment::Perfect, 0};
  judgments[1] = {};
  draw(NoteSide::Center, .1);
  expect(brightness(1000, y) == 6 * one && brightness(920, y) == 2 * one,
         "extra hit particle layers draw independently alongside the primary "
         "burst");
  draw(NoteSide::Center, .8);
  expect(brightness(1104, y) == 0,
         "Hold ends at its configured release duration");
  judgments[1] = {Judgment::Perfect, .5};
  draw(NoteSide::Center, .6);
  expect(brightness(1088, y) == 0,
         "a successful tail stops Hold emission immediately");
}

} // namespace
int testMain() {
  test::Scene scene;
  flashes(scene);
  particles(scene);
  return 0;
}
