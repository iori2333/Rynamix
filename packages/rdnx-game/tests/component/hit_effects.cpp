#include <dnx/game/playfield_renderer.h>
#include "scene.h"

namespace {
using namespace dnx;

void flashes(test::Scene &scene) {
  game::HitEffects effects;
  game::HitVisuals hits;

  for (int i = 0; i < 3; i++) {
    const auto color = (0xff000000u >> (8 * i)) | 255;
    const auto offset = -40.f * (i + 1);
    render::AnimationComposition comp;
    comp.duration = .15;
    comp.referenceWidth = 300;
    auto &beam = comp.layers.emplace_back();
    beam.type = render::AnimationComposition::Layer::Type::Sprite;
    beam.texture = scene.solid(1, 1, color);
    beam.size = {40, 20};
    beam.pivot = {.5f, 1};
    beam.scaleWithWidth = true;
    beam.y = render::AnimationTrack::constant(offset);
    hits.flash[0][i] = comp;
    hits.flash[1][i] = comp;
  }

  hits.mixerFlash.duration = .15;
  {
    auto &beam = hits.mixerFlash.layers.emplace_back();
    beam.type = render::AnimationComposition::Layer::Type::Sprite;
    beam.texture = scene.solid(1, 1, 0xffffffff);
    beam.size = {60, 40};
    beam.pivot = {.25f, .5f};
  }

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

  const auto makeParticleComp = [&](render::TextureView tex) {
    render::AnimationComposition comp;
    auto &layer = comp.layers.emplace_back();
    layer.type = render::AnimationComposition::Layer::Type::Particles;
    layer.blend = render::BlendMode::Add;
    auto &em = layer.particles.emplace();
    em.texture = tex;
    em.maxLife = 1;
    em.life = render::AnimationTrack::constant(1);
    em.size = render::AnimationTrack::constant(18);
    em.tint = render::ColorTrack::constant({.06f, .06f, .06f, 1});
    em.burst = 1;
    return comp;
  };

  const auto tex = scene.solid(1, 1, 0xffffffff);
  auto comp = makeParticleComp(tex);
  hits.mixer = comp;

  comp.referenceWidth = 150;
  comp.layers[0].particles->scaleCountWithWidth = true;
  comp.layers[0].particles->burst = 2;
  hits.perfect[1] = comp;

  comp.layers[0].particles->burst = 3;
  comp.layers[0].x = render::AnimationTrack::constant(10);
  hits.perfect[0] = comp;

  auto holdComp = makeParticleComp(tex);
  holdComp.layers[0].particles->burst = 0;
  holdComp.layers[0].particles->rate = 4;
  holdComp.layers[0].particles->releaseDuration = .25f;
  holdComp.layers[0].particles->scaleCountWithWidth = true;
  holdComp.layers[0].particles->hasVelocity = true;
  holdComp.layers[0].particles->velocity[0] =
      render::AnimationTrack::constant(80);
  holdComp.layers[0].x = render::AnimationTrack::constant(30);
  holdComp.layers[0].particles->offset = {20, 0};
  hits.hold[0] = holdComp;

  holdComp.layers[0].x = render::AnimationTrack::constant(0);
  holdComp.layers[0].particles->offset = {};
  holdComp.layers[0].particles->rate = 2;
  holdComp.layers[0].particles->scaleCountWithWidth = false;
  hits.hold[1] = holdComp;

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

  auto extra = hits.perfect[0].layers[0];
  extra.particles->burst = 1;
  extra.particles->seedOffset = 1009u;
  extra.x = render::AnimationTrack::constant(-10);
  extra.order = 1;
  hits.perfect[0].layers.push_back(extra);
  notes[0].type = NoteType::Tap;
  judgments[0] = {Judgment::Perfect, 0};
  judgments[1] = {};
  draw(NoteSide::Center, .1);
  expect(brightness(1000, y) == 6 * one && brightness(920, y) == 2 * one,
         "extra hit particle layers draw independently alongside the primary "
         "burst");
  notes[0].type = NoteType::Hold;
  judgments[0].result = Judgment::Good;
  judgments[1] = {Judgment::Miss, .5};
  draw(NoteSide::Center, .8);
  expect(brightness(1104, y) == 0,
         "Hold ends at its configured release duration");
  judgments[1] = {Judgment::Perfect, .5};
  draw(NoteSide::Center, .6);
  expect(brightness(1088, y) == 0,
         "a successful tail stops Hold emission immediately");

  // Overlapping Holds cap active particle emitters to the newest slots, and
  // expired Holds do not occupy those slots.
  {
    auto stackedComp = makeParticleComp(tex);
    stackedComp.layers[0].particles->burst = 0;
    stackedComp.layers[0].particles->rate = 10;
    stackedComp.layers[0].particles->releaseDuration = .1f;
    stackedComp.layers[0].particles->maxLife = .25f;
    stackedComp.layers[0].particles->life =
        render::AnimationTrack::constant(.25f);
    hits.hold[0] = stackedComp;

    Chart stackedChart;
    std::vector<NoteJudgment> stackedJudgments;
    constexpr int totalHolds = 12;
    for (int i = 0; i < totalHolds; ++i) {
      const float pos = 0.2f + i * 0.35f;
      const float start = i * 0.02f;
      const auto headId = NoteId{i * 2 + 1};
      const auto tailId = NoteId{i * 2 + 2};
      stackedChart.notes.push_back(
          {headId, NoteType::Hold, start, pos, .2f, tailId});
      stackedChart.notes.push_back({tailId, NoteType::Sub, 5.f, pos, .2f});
      stackedJudgments.push_back({Judgment::Perfect, start});
      stackedJudgments.push_back({});
    }
    // Add an already-expired interrupted Hold with a newer head timestamp to
    // verify expired holds are filtered out before occupying pool slots.
    stackedChart.notes.push_back(
        {NoteId{101}, NoteType::Hold, .24f, 4.6f, .2f, NoteId{102}});
    stackedChart.notes.push_back({NoteId{102}, NoteType::Sub, 5.f, 4.6f, .2f});
    stackedJudgments.push_back({Judgment::Perfect, .24f});
    stackedJudgments.push_back({Judgment::Miss, .25f});

    effects.prepareChart(stackedChart);
    scene.clear();
    effects.draw(scene.device->canvas(), hits, stackedChart.notes,
                 NoteSide::Center, std::nullopt, .5, 1, 1, stackedJudgments,
                 game::HitEffectLayer::Particles, ParticleDetail::More);
    int litCount = 0;
    for (int i = 0; i < totalHolds; ++i) {
      const auto &note = stackedChart.notes[static_cast<std::size_t>(i * 2)];
      const float cx = noteStart(note, NoteSide::Center) +
                       noteWidth(note, NoteSide::Center) / 2.f;
      const bool lit = brightness(cx, y) > 0;
      if (lit) {
        ++litCount;
      }
      if (i < totalHolds - 8) {
        expect(!lit, "oldest overlapping holds are evicted past lane cap");
      } else {
        expect(lit, "newest overlapping holds remain active within lane cap");
      }
    }
    expect(litCount == 8, "center lane caps simultaneous Hold emitters to 8");
  }
}

} // namespace
int testMain() {
  test::Scene scene;
  flashes(scene);
  particles(scene);
  return 0;
}
