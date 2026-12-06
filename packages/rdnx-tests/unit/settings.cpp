#include "dnx/settings.h"
#include "dnx/json.h"

#include "test.h"

int testMain(int, char **) {
  using namespace dnx;
  nlohmann::json legacy = GameOptions{};
  legacy.erase("preferBottomInOverlap");
  legacy.erase("judgeMode");
  legacy.erase("accel");
  legacy.erase("autoMode");
  legacy.erase("characterHealth");
  const auto defaults = legacy.get<GameOptions>();
  expect(defaults.autoplay.mode == AutoMode::Off,
         "settings without an Auto choice start in manual mode");
  expect(!defaults.preferBottomInOverlap,
         "missing overlap preference defaults to off");
  expect(defaults.judgeMode == JudgeMode::Default,
         "older settings use Default judge mode");
  expect(!defaults.accel, "older settings use linear approach movement");
  expect(defaults.characterHealth,
         "older settings enable character health by default");
  legacy["preferClosestNote"] = false;
  const auto migrated = legacy.get<GameOptions>();
  expect(migrated.preferBottomInOverlap,
         "a saved legacy overlap preference keeps its behavior");

  return 0;
}
