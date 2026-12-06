#include "test.h"
#include <print>
#ifdef RDNX_TEST_PLATFORM
#include "dnx/platform.h"
#endif
int testMain(int argc, char **argv);
int main(int argc, char **argv) try {
#ifdef RDNX_TEST_PLATFORM
  dnx::platform::initialize();
#endif
#ifndef RDNX_TEST_SCENARIOS
  expect(argc == 1, "native contracts accept no scenario arguments");
#endif
  return testMain(argc, argv);
} catch (const std::exception &error) {
  std::println(stderr, "{}: {}", RDNX_TEST_NAME, error.what());
  return 1;
} catch (...) {
  std::println(stderr, "{}: unknown exception", RDNX_TEST_NAME);
  return 1;
}
