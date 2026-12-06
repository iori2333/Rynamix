#include "render.h"
#include <print>
int testMain(int, char **) {
  test::RenderFixture fixture(320, 180, 320, 180, "not-a-real-driver");
  expect(!fixture.renderer.driverName().empty(),
         "unknown renderer selection falls back to a usable driver");
  std::println("renderer fallback contract passed");
  return 0;
}
