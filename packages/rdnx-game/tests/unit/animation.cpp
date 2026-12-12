#include "dnx/game/animation.h"
#include "dnx/tests/test.h"

int testMain() {
  using namespace dnx;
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
  clip.track("fade").validateValues(0, 1);
  for (auto name : {"mix", "speed"}) {
    bool rejected = false;
    try {
      clip.track(name).validateValues(0, 6);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected, "reject out-of-bounds keys and randomized gains");
  }
  clip.track("line").validateFrames(2);
  for (auto name : {"line", "mix", "speed"}) {
    bool rejected = false;
    try {
      clip.track(name).validateFrames(name == std::string_view("line") ? 1
                                                                       : 10);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected,
           "reject invalid, interpolated or randomized image indices");
  }
  return 0;
}
