#include <cmath>

#include <dnx/render/animation.h>
#include <dnx/render/composition.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx::render;
  using Curve = AnimationTrack::Curve;
  const Curve mix{Interpolation::Linear, {{0, 4}, {2, 8}}};
  AnimationClip clip(
      2, false,
      {
          {"line",
           AnimationTrack(Curve{Interpolation::Step, {{0, 0}, {1, 1}}})},
          {"opacity",
           AnimationTrack(Curve{Interpolation::EaseInQuad, {{0, 1}, {2, 0}}})},
          {"mix", AnimationTrack(mix)},
          {"speed", AnimationTrack(Curve{}, mix)},
          {"fade",
           AnimationTrack(Curve{Interpolation::Sqrt, {{0, .2f}, {2, 1}}})},
          {"smooth",
           AnimationTrack(Curve{Interpolation::SmoothStep, {{0, 0}, {2, 1}}})},
          {"hermite", AnimationTrack(Curve{Interpolation::Hermite,
                                           {{0, 0, 0, 2}, {2, 1, 0, 0}}})},
      });
  near(clip.sample("line", .999), 0, 1e-6, "step holds before key");
  near(clip.sample("line", 1), 1, 1e-6, "step switches on key");
  near(clip.sample("mix", 1), 6, 1e-6, "linear midpoint");
  near(clip.sample("mix", -1), 4, 1e-6, "clamp before start");
  near(clip.sample("mix", 3), 8, 1e-6, "hold final key");
  near(clip.track("speed").sample(1, .25f), 1.5, 1e-6, "seeded curve range");
  near(clip.sample("fade", .5), .6, 1e-6, "square root approach");
  near(clip.sample("smooth", .5), .15625, 1e-6, "smooth step");
  near(clip.sample("hermite", 1), 1, 1e-6, "Hermite uses segment duration");

  // Per-segment easing and semantic procedural tracks.
  const AnimationTrack segmented(
      Curve{Interpolation::Linear,
            {{0, 0, 0, 0, Interpolation::EaseOutCubic}, {1, 1}, {2, 0}}});
  near(segmented.sample(.5), .875, 1e-6, "per-segment easeOutCubic");
  near(segmented.sample(1.5), .5, 1e-6, "falls back to curve default mode");

  const auto env = AnimationTrack::envelope(
      {.fadeIn = .2, .fadeOut = .2, .span = 1., .peak = .8f, .base = 0});
  near(env.sample(0), 0, 1e-6, "envelope starts at base");
  near(env.sample(.1), .4, 1e-6, "envelope midpoint fade-in");
  near(env.sample(.5), .8, 1e-6, "envelope plateau");
  near(env.sample(.9), .4, 1e-6, "envelope midpoint fade-out");
  near(env.sample(1), 0, 1e-6, "envelope ends at base");

  const auto wave =
      AnimationTrack::wave({.kind = AnimationTrack::Wave::Kind::Sine,
                            .period = 2.,
                            .amp = .5f,
                            .base = 1.f});
  near(wave.sample(0), 1, 1e-6, "sine wave origin");
  near(wave.sample(.5), 1.5, 1e-6, "sine wave peak");

  const auto pulse = AnimationTrack::pulse(
      {.every = 1., .duty = .4, .attack = .25, .amp = .5f, .base = 0});
  near(pulse.sample(.1), .5, 1e-5, "pulse peaks at attack");
  near(pulse.sample(.5), 0, 1e-6, "pulse returns to base after duty");

  const auto staggered = AnimationTrack::pulse({.every = 1.,
                                                .duty = .4,
                                                .attack = .25,
                                                .amp = .5f,
                                                .base = 0,
                                                .stagger = 2});
  near(staggered.sample(.1, .1f), .5, 1e-5,
       "first stagger bucket peaks at 0.1");
  near(staggered.sample(.1, .6f), 0, 1e-6,
       "second stagger bucket is off at 0.1");
  near(staggered.sample(.6, .6f), .5, 1e-5,
       "second stagger bucket peaks half-period later");

  const auto composed = AnimationTrack::compose(
      AnimationTrack::Compose::Op::Mul,
      {env, AnimationTrack::compose(AnimationTrack::Compose::Op::Add,
                                    {AnimationTrack::constant(1), pulse})});
  near(composed.sampleAt(.5, .1), 1.2, 1e-5,
       "composed envelope uses local clock while pulse uses clip clock");

  AnimationPlayer player;
  player.advance(.5, 2);
  near(player.sample(clip, "opacity"), .75, 1e-6, "rate and easing");
  player.pause(true);
  player.advance(4);
  near(player.elapsed(), 1, 1e-6, "paused");
  player.pause(false);
  player.seek(.5);
  expect(!player.crossed(.5), "seek does not emit crossings");
  player.advance(4.5);
  expect(player.crossed(.5, 2), "long frame crosses repeated event");
  clip.setLoop(true);
  near(clip.sample("mix", -1), 6, 1e-6, "negative clock wraps");
  near(clip.sample("mix", 4), 4, 1e-6, "cycle starts on boundary");
  const AnimationClip loop(
      1, true,
      {{"frame", AnimationTrack(Curve{Interpolation::Step,
                                      {{0, 0}, {.25, 1}, {.75, 2}}})}});
  expect(loop.frame(.25) == 1 && loop.frame(.75) == 2 && loop.frame(1) == 0 &&
             loop.frame(0, true) == 2 && loop.frame(.25, true) == 1 &&
             loop.frame(.75, true) == 0,
         "variable duration sprites in both directions");

  AnimationComposition::ParticleEmitter emitter;
  emitter.burst = 3;
  emitter.rate = 4;
  emitter.scaleCountWithWidth = true;
  expect(emitter.burstCount(1e10f) == 4096 &&
             emitter.emissionRate(1e10f) == 4096,
         "particle limits apply after multiplying by width");
  emitter.life = AnimationTrack::constant(1);
  emitter.size = AnimationTrack::constant(8);
  emitter.sizeOverLife = AnimationTrack::constant(.5f);
  emitter.tint = ColorTrack::constant({1, .5f, .25f, .75f});
  std::vector<Sprite> batch;
  emitter.append(batch, -.1f, 0, 1, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  emitter.append(batch, 1, 0, 1, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  expect(batch.empty(), "Skip particles outside their lifetime");
  emitter.append(batch, .25f, 0, 1, {13, 16}, {-3, 3}, {1, 1}, 0, {1, 1, 1, 1});
  expect(batch.size() == 1 && batch[0].origin.x == 13 &&
             batch[0].origin.y == 16 && batch[0].size.x == 12 &&
             batch[0].tint.a == .75f,
         "Particle emitter applies world scale and tint");

  AnimationComposition::ParticleEmitter radial;
  radial.shape = AnimationComposition::ParticleEmitter::Shape::Ring;
  radial.ringRadius = {100, 100};
  radial.outward = true;
  radial.life = AnimationTrack::constant(2);
  radial.speed = AnimationTrack::constant(50);
  radial.size = AnimationTrack::constant(10);
  batch.clear();
  radial.append(batch, 0, 0, 7, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  radial.append(batch, 1, 1, 7, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  expect(batch.size() == 2, "radial emitter appends start and moved samples");
  const float r0 = std::hypot(batch[0].origin.x, batch[0].origin.y);
  const float r1 = std::hypot(batch[1].origin.x, batch[1].origin.y);
  const float dot = batch[0].origin.x * batch[1].origin.x +
                    batch[0].origin.y * batch[1].origin.y;
  expect(std::abs(r0 - 100.f) < .01f && std::abs(r1 - 150.f) < .5f &&
             dot > r0 * r1 * .999f,
         "ring emitter spawns on XY ring and moves strictly outward");

  const auto constTrack = AnimationTrack::constant(5.f);
  const auto rangeTrack = AnimationTrack::range(10.f, 20.f);
  expect(constTrack.isTimeInvariant() && rangeTrack.isTimeInvariant() &&
             !clip.track("mix").isTimeInvariant() && !env.isTimeInvariant(),
         "time-invariant check accepts constants and static ranges only");
  near(rangeTrack.invariantValue(.25f), 12.5, 1e-6,
       "invariantValue interpolates static range");

  AnimationComposition::ParticleEmitter rangedVel;
  rangedVel.life = AnimationTrack::constant(2);
  rangedVel.size = AnimationTrack::constant(8);
  rangedVel.hasVelocity = true;
  rangedVel.velocity[0] = AnimationTrack::range(100.f, 200.f);
  batch.clear();
  rangedVel.append(batch, .5f, .5, 42, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  rangedVel.append(batch, 1.f, 1., 42, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  expect(batch.size() == 2 && batch[0].origin.x >= 50.f &&
             batch[0].origin.x <= 100.f,
         "static range velocity moves within expected bounds");
  near(batch[1].origin.x, batch[0].origin.x * 2.f, 1e-4,
       "static range velocity integrates linearly without drag");

  AnimationComposition::ParticleEmitter boxZ;
  boxZ.shape = AnimationComposition::ParticleEmitter::Shape::Box;
  boxZ.shapeSize = {0, 0, 0};
  boxZ.use3D = true;
  boxZ.randomDirection = 0;
  boxZ.life = AnimationTrack::constant(2);
  boxZ.speed = AnimationTrack::constant(500);
  boxZ.gravity = 200;
  boxZ.size = AnimationTrack::constant(8);
  batch.clear();
  boxZ.append(batch, 1.f, 1., 7, {}, {1, 1}, {1, 1}, 0, {1, 1, 1, 1});
  expect(batch.size() == 1, "directional 3D box emits particle");
  near(batch[0].origin.x, 0.f, 1e-4,
       "randomDirection=0 keeps box startSpeed along +Z with zero XY drift");
  near(batch[0].origin.y, 100.f, 1e-3,
       "gravity accelerates particle downward by 0.5*g*t^2");
  return 0;
}
