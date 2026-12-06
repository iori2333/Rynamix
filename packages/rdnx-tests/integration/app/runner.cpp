#include "scenarios.h"
#include <algorithm>
#include <array>
#include <print>
#include <string_view>

namespace {
struct Scenario {
  std::string_view argument;
  void (*run)(dnx::App &, const std::filesystem::path &);
  std::string_view contract;
};
constexpr auto scenarios = std::array{
#define RDNX_APP_CASE(name, function, contract)                                \
  Scenario{"--" #name, function, contract},
#include "app_cases.inc"
#undef RDNX_APP_CASE
};
} // namespace
int testMain(int argc, char **argv) {
  if (argc == 2 && std::string_view(argv[1]) == "--list") {
    for (const auto &scenario : scenarios)
      std::println("{}: {}", scenario.argument, scenario.contract);
    return 0;
  }
  expect(argc == 2,
         "select exactly one registered application contract; use --list");
  const auto selected = std::ranges::find(scenarios, std::string_view(argv[1]),
                                          &Scenario::argument);
  expect(selected != scenarios.end(),
         "unknown application contract; use --list");
  std::println("contract: {}", selected->contract);
  test::AppFixture fixture;
  selected->run(fixture.app, fixture.settingsFile);
  return 0;
}
