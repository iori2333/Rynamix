#include "scenarios.h"
#include <algorithm>
#include <array>
#include <print>
#include <string_view>

namespace {
enum class Fixture { packaged, packages, singles };
struct Scenario {
  std::string_view argument;
  void (*run)(dnx::App &, const std::filesystem::path &);
  Fixture fixture;
  std::string_view contract;
};
constexpr auto scenarios = std::array{
#define RDNX_APP_CASE(name, function, fixture, contract)                       \
  Scenario{"--" #name, function, Fixture::fixture, contract},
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
  std::optional<std::filesystem::path> packages;
  if (selected->fixture != Fixture::packaged) {
    packages = std::filesystem::path(DNX_MUSIC_FIXTURES) /
               (selected->fixture == Fixture::singles ? "singles" : "external");
  }
  std::println("contract: {}", selected->contract);
  test::AppFixture fixture(packages);
  selected->run(fixture.app, fixture.settingsFile);
  return 0;
}
