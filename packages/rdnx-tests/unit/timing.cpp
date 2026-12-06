#include "dnx/chart.h"
#include "dnx/note_geometry.h"
#include "test.h"
int testMain(int, char **) {
  dnx::Chart chart;
  chart.barPerMin = 48.75f;
  chart.timeOffset = -.018f;
  near(dnx::chartBars(0, chart), chart.timeOffset, .00001,
       "chart clock applies its offset");
  near(dnx::audioSeconds(dnx::chartBars(2, chart), chart), 2, .00001,
       "seeking inverts the chart clock");
  const dnx::NoteMovement linear{{0, 100}, {0, 0}, {0, -100}, 1, 1, false};
  std::array<dnx::Point, 2> points;
  int index = 0;
  for (const float bpm : {90.f, 270.f}) {
    const float barsPerMinute = bpm / 4.f;
    auto movement = linear;
    movement.enterSpeed = 2 * dnx::normalizedDropSpeed(1, barsPerMinute);
    points[index++] = movement.at(8, 8 - .3 * barsPerMinute / 60, .04);
  }
  near(points[0].y, points[1].y, .001,
       "equal seconds before a note have equal positions across BPMs");
  near(dnx::normalizedDropSpeed(1.6f, 48.25f) /
           dnx::normalizedDropSpeed(.8f, 48.25f),
       2, .000001, "scroll speed scales movement");
  auto accel = linear;
  accel.accel = true;
  near(accel.at(1, 1, .04).y, linear.at(1, 1, .04).y, .0001,
       "acceleration preserves the judgment line at note time");
  expect(accel.at(1, .5, .04).y > linear.at(1, .5, .04).y,
         "accelerated approach starts slower than linear movement");
  return 0;
}
