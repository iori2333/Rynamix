#include "dnx/chart.h"
#include "dnx/judgment.h"
#include "dnx/layout.h"
#include "dnx/note_geometry.h"
#include <cmath>
#include <print>

#include "test.h"

int testMain(int, char **) {

  for (const auto travel :
       {dnx::NoteMovement{{0, 100}, {0, 0}, {0, -100}, 1, 1, false}}) {
    std::array<dnx::Point, 2> points;
    int index = 0;
    for (const float bpm : {90.f, 270.f}) {
      const float barsPerMinute = bpm / 4.f;
      auto movement = travel;
      movement.enterSpeed = movement.exitSpeed =
          2 * dnx::normalizedDropSpeed(1.f, barsPerMinute);
      const double remainingBars = .3 * barsPerMinute / 60.0;
      points[index++] = movement.at(8, 8 - remainingBars, .0390625);
      near(60.0 / barsPerMinute / movement.enterSpeed, 2.0 / 3.0, .000001,
           "Travel time in seconds must be independent of BPM");
    }
    near(points[0].x, points[1].x, .001,
         "Equal seconds before hit must give equal horizontal position");
    near(points[0].y, points[1].y, .001,
         "Equal seconds before hit must give equal vertical position");
  }
  const float slow = dnx::normalizedDropSpeed(.8f, 48.25f);
  const float fast = dnx::normalizedDropSpeed(1.6f, 48.25f);
  near(fast / slow, 2, .000001,
       "The player's scroll speed must still control movement");
  const dnx::NoteMovement movement{{0, 100}, {0, 0}, {0, -100}, 1, 1, true};
  near(movement.at(1, 0, .04).y, 100, .0001, "Accel starts at the same edge");
  near(movement.at(1, .5, .04).y, 62.5, .0001,
       "Accel travels less than half the distance in the first half");
  near(movement.at(1, 1, .04).y, 0, .0001,
       "Accel reaches the line at the same judgment time");
  check(movement.at(1, -.5, .04).y > movement.at(1, 0, .04).y,
        "Accel extends the approach for an offscreen hold tail");
  std::println("90 / 270 BPM: Piano, Pad and Hold have equal positions and "
               "0.666667s travel at speed 1");

  return 0;
}
