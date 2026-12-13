#include <nlohmann/json.hpp>

#include <dnx/animation_reader.h>
#include <dnx/tests/test.h>

int testMain() {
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
  auto clip = readAnimationClip(data);
  expect(clip.duration() == 2 && !clip.loops() && clip.tracks().size() == 7,
         "read the duration, loop mode and all named tracks");
  near(clip.track("speed").sample(1, .25f), 1.5, 1e-6,
       "read randomized track bounds");
  near(clip.sample("hermite", 1), 1, 1e-6, "read keyframe slopes");
  data["loop"] = true;
  expect(readAnimationClip(data).loops(), "read loop mode");

  for (const auto &bad :
       {"[]", "[[0,true]]", "[[0,1],[0,2]]", "[[2,1],[1,0]]", "[[3,1]]"}) {
    data["tracks"]["mix"]["keys"] = json::parse(bad);
    bool rejected = false;
    try {
      readAnimationClip(data);
    } catch (const std::invalid_argument &) {
      rejected = true;
    }
    expect(rejected, "reject malformed timeline");
  }

  return 0;
}
