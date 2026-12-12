#include "dnx/game/hit_effects.h"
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
  const float x = scene.layout.sideLine.center.x;
  const float y = scene.layout.pianoLine.center.y;
  const auto draw = [&](NoteSide side, Judgment judgment,
                        RegionType region = RegionType::None, double age = .1) {
    const std::array judgments{NoteJudgment{judgment, 0}};
    scene.clear();
    effects.draw(scene.device->canvas(), hits, notes, side, region,
                 scene.layout, age, 1, 1, judgments,
                 game::HitEffectLayer::Flash, ParticleDetail::Off);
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
  draw(NoteSide::Center, Judgment::Perfect, RegionType::None, .15);
  expect(scene.pixel(994, y - 50) == 0, "expired flash is removed");
  for (auto side : {NoteSide::Left, NoteSide::Right}) {
    draw(side, Judgment::Perfect, RegionType::Mixer);
    const float wall = side == NoteSide::Left ? canvas::mirrorX(x) : x;
    expect(scene.pixel(wall, 510) == 0xffffff && !scene.pixel(wall, 570),
           "Mixer flash uses its own pivot");
    draw(side, Judgment::Miss, RegionType::Mixer);
    expect(!scene.pixel(wall, 510), "Mixer skips misses");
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
  std::array<NoteJudgment, 2> judgments{NoteJudgment{Judgment::Perfect, 0},
                                        NoteJudgment{}};
  const auto draw = [&](NoteSide side, double age,
                        ParticleDetail detail = ParticleDetail::More,
                        RegionType region = RegionType::None) {
    scene.clear();
    effects.draw(scene.device->canvas(), hits, notes, side, region,
                 scene.layout, age, 1, 1, judgments,
                 game::HitEffectLayer::Particles, detail);
  };
  const float x = scene.layout.sideLine.center.x,
              y = scene.layout.pianoLine.center.y;
  const auto brightness = [&](float px, float py) {
    return scene.pixel(px, py) & 255;
  };
  draw(NoteSide::Right, .1, ParticleDetail::More, RegionType::Mixer);
  const int one = brightness(x, 540);
  expect(one > 0 && one < 20, "a fixed Mixer burst ignores width");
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
