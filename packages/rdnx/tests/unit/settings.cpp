#include <dnx/settings.h>
#include <dnx/tests/test.h>

int testMain() {
  using namespace dnx;
  using Json = nlohmann::json;
  const Json defaults = ViewerSettings{};
  const auto load = [](const Json &data) {
    return Json(data.get<ViewerSettings>());
  };
  expect(load(Json::object()) == defaults, "empty settings use all defaults");
  ViewerSettings settings;
  expect(settings.gameplayTheme == defaultThemeId &&
             settings.gameOptions.autoplay.mode == AutoMode::Off,
         "first launch uses the default settings");
  settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
  settings.gameOptions.judgeMode = JudgeMode::Strict;
  settings.volume = 0;
  settings.apFcIndicator = false;
  settings.librarySelection.songKey = "sample";
  settings.decorations.paths[0].clear();
  const Json saved = settings;
  expect(load(saved) == saved, "all saved settings round-trip");

  for (const auto &[key, value] : defaults.items()) {
    auto partial = saved;
    partial.erase(key);
    auto expected = saved;
    expected[key] = value;
    expect(load(partial) == expected, key);
  }

  for (const auto group : {"gameOptions", "decorations", "librarySelection"}) {
    for (const auto &[key, value] : defaults.at(group).items()) {
      auto partial = saved;
      partial[group].erase(key);
      auto expected = saved;
      expected[group][key] = value;
      expect(load(partial) == expected, key);
    }
  }

  expect(load({{"volume", 0},
               {"apFcIndicator", false},
               {"gameOptions", {{"autoMode", "full"}, {"judgeMode", "strict"}}},
               {"librarySelection", {{"song", "sample"}}},
               {"decorations", {{"characters", ""}}}}) == saved,
         "partial settings preserve explicit zero, false and empty paths");

  const auto rejected = [](const Json &data) {
    try {
      (void)data.get<ViewerSettings>();
    } catch (const Json::exception &) {
      return true;
    } catch (const std::invalid_argument &) {
      return true;
    }
    return false;
  };
  expect(rejected({{"volume", "loud"}}) && rejected({{"gameOptions", nullptr}}),
         "provided settings must have the expected types");
  auto invalid = saved;
  invalid["gameOptions"]["autoMode"] = "test";
  expect(rejected(invalid), "only full enables full autoplay");
  invalid = saved;
  invalid["gameOptions"]["judgeMode"] = "unknown";
  expect(rejected(invalid), "unknown judge modes are rejected");
  return 0;
}
