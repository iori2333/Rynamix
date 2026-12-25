#include <nlohmann/json.hpp>

#include <dnx/animation_reader.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  using nlohmann::json;
  const TrackContext ctx{.duration = 2, .bpm = 120};
  const auto read = [&](const char *text) {
    return readAnimationTrack(json::parse(text), ctx);
  };

  near(readTimeValue(json("2b"), 120), 1., 1e-6, "beat time value");
  near(read(R"({"min":0,"max":{"keys":[[0,4],[2,8]]}})").sample(1, .25f), 1.5,
       1e-6, "read randomized track bounds");
  near(read(R"({"range":[10,20]})").sample(0, .5f), 15, 1e-6,
       "read scalar range");
  near(read(R"({"from":0,"to":10,"at":["1b","3b"],"ease":"outCubic"})")
           .sample(1),
       8.75, 1e-5, "read beat-addressed from/to tween with easing");
  near(read(R"({"ease":"hermite","keys":[[0,0,0,2],[2,1,0,0]]})").sample(1), 1,
       1e-6, "read keyframe slopes");
  near(read(R"({"fadeIn":0.4,"fadeOut":0.4,"peak":0.8})").sample(1), .8, 1e-6,
       "read envelope track");
  near(read(R"({"wave":"sine","period":"4b","base":1,"amp":0.5})").sample(.5),
       1.5, 1e-5, "read wave track");
  near(read(R"({"pulse":{"every":"2b","duty":0.4,"attack":0.25,"amp":0.5}})")
           .sample(.1),
       .5, 1e-5, "read beat pulse track");
  const auto staggered = read(
      R"({"pulse":{"every":"2b","duty":0.4,"attack":0.25,"amp":1,"stagger":2}})");
  near(staggered.sampleAt(0., .1, .1f), 1., 1e-5, "stagger bucket 0 peak");
  near(staggered.sampleAt(0., .1, .6f), 0., 1e-5, "stagger bucket 1 quiet");

  const auto grad = readColorTrack(
      json::parse(
          R"({"ease":"linear","stops":[[0,"#FF0000"],[1,"#0000FF80"]]})"),
      {.duration = 1});
  const auto mid = grad.sample(.5);
  near(mid.r, .5, 1e-3, "gradient red midpoint");
  near(mid.b, .5, 1e-3, "gradient blue midpoint");
  near(mid.a, .751, 5e-3, "gradient alpha midpoint");

  for (const auto &bad :
       {"[]", "[[0,true]]", "[[0,1],[0,2]]", "[[2,1],[1,0]]", "[[3,1]]"}) {
    json track;
    track["keys"] = json::parse(bad);
    bool rejected = false;
    try {
      readAnimationTrack(track, ctx);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected, "reject malformed track timeline");
  }

  return 0;
}
