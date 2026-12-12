#include "dnx/animation.h"
#include "test.h"
#include <nlohmann/json.hpp>

int testMain(int, char **) {
  using namespace dnx;
  using nlohmann::json;
  auto data = json::parse(R"({
    "duration":2,
    "tracks":{
      "line":{"interpolation":"step","keys":[[0,0],[1,1]]},
      "opacity":{"interpolation":"easeInQuad","keys":[[0,1],[2,0]]},
      "mix":{"keys":[[0,4],[2,8]]},
      "speed":{"min":0,"max":{"keys":[[0,4],[2,8]]}},
      "fade":{"interpolation":"sqrt","keys":[[0,0.2],[2,1]]},
      "smooth":{"interpolation":"smoothStep","keys":[[0,0],[2,1]]},
      "hermite":{"interpolation":"hermite","keys":[[0,0,0,2],[2,1,0,0]]}
    }})");
  auto clip = AnimationClip::read(data);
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
  data["loop"] = true;
  clip = AnimationClip::read(data);
  near(clip.sample("mix", -1), 6, 1e-6, "negative clock wraps");
  near(clip.sample("mix", 4), 4, 1e-6, "cycle starts on boundary");
  const auto loop = AnimationClip::read(json::parse(R"({
    "duration":1,"loop":true,
    "tracks":{"frame":{"interpolation":"step","keys":[[0,0],[0.25,1],[0.75,2]]}}
  })"));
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
  for (const auto &bad :
       {"[]", "[[0,true]]", "[[0,1],[0,2]]", "[[2,1],[1,0]]", "[[3,1]]"}) {
    data["tracks"]["mix"]["keys"] = json::parse(bad);
    bool rejected = false;
    try {
      AnimationClip::read(data);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected, "reject malformed timeline");
  }
  return 0;
}
