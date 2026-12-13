#include <cmath>

#include <dnx/render/geometry.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx::render;
  Viewport view{{1920, 1080}, {0.5f, 0, 1365, 768}};
  expect(view.contains({.5f, 0}) && !view.contains({0, 0}) &&
             !view.contains({1365.5f, 20}) && !view.contains({20, 768}),
         "Letterbox boundaries are half open");
  const auto center = view.toPixels({960, 540});
  expect(center.x == 683 && center.y == 384, "Fractional offset");
  const auto p = view.toLogical(view.toPixels({34.75f, 236.25f}));
  expect(std::abs(p.x - 34.75f) < .001f && std::abs(p.y - 236.25f) < .001f,
         "Input and presentation agree");
  view.bounds = {0, 60, 1280, 720};
  expect(!view.contains({300, 59}) && view.toLogical({300, 59}).y < 0,
         "Unclamped releases outside playfield");
  view.bounds = {};
  expect(!view.valid() && !view.contains({0, 0}), "Minimized output");
  return 0;
}
