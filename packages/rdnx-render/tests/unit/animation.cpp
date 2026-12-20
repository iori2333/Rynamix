#include <dnx/render/animation.h>
#include <dnx/render/particles.h>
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

  ParticleProfile profile;
  profile.burst = 3;
  profile.emission = 4;
  profile.scaleWithWidth = true;
  expect(profile.burstCount(1e10f) == 4096 &&
             profile.emissionRate(1e10f) == 4096,
         "particle limits apply after multiplying by width");
  const auto constant = [](float value) {
    Curve curve;
    curve.constant = value;
    return AnimationTrack(std::move(curve));
  };
  profile.life = constant(1);
  profile.size = constant(8);
  profile.sizeCurve = constant(.5f);
  profile.colorTracks.fill(constant(1));
  profile.position = {3, 4, 0};
  profile.offset = {1, 2};
  profile.startColor = {1, .5f, .25f, .75f};
  std::vector<Sprite> batch;
  profile.append(batch, -.1f, 1, {}, {1, 1});
  profile.append(batch, 1, 1, {}, {1, 1});
  expect(batch.empty(), "Skip particles outside their lifetime");
  profile.append(batch, .25f, 1, {20, 10}, {-2, 1}, 3);
  expect(batch.size() == 1 && batch[0].origin.x == 13 &&
             batch[0].origin.y == 16 && batch[0].size.x == 12 &&
             batch[0].tint.a == .75f,
         "Mirror the emitter independently from the sprite");

  ParticleProfile radial;
  radial.life = constant(2);
  radial.speed = constant(50);
  radial.size = constant(10);
  radial.sizeCurve = constant(1);
  radial.colorTracks.fill(constant(1));
  radial.startColor = {1, 1, 1, 1};
  radial.quaternion = {0, 0, 0, 1};
  radial.emitRadius = {100, 100};
  batch.clear();
  radial.append(batch, 0, 7, {}, {1, 1});
  radial.append(batch, 1, 7, {}, {1, 1});
  expect(batch.size() == 2, "radial emitter appends start and moved samples");
  const float r0 = std::hypot(batch[0].origin.x, batch[0].origin.y);
  const float r1 = std::hypot(batch[1].origin.x, batch[1].origin.y);
  const float dot = batch[0].origin.x * batch[1].origin.x +
                    batch[0].origin.y * batch[1].origin.y;
  expect(std::abs(r0 - 100.f) < .01f && std::abs(r1 - 150.f) < .5f &&
             dot > r0 * r1 * .999f,
         "emitRadius spawns on the XY ring and moves strictly outward");
  return 0;
}
