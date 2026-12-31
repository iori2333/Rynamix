#include <array>

#include <dnx/library_selection.h>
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
  settings.gameOptions.autoplay.mode = AutoMode::FullAuto;
  settings.gameOptions.judgeMode = JudgeMode::Strict;
  settings.volume = 0;
  settings.audioOffsetMs = 45;
  settings.apFcIndicator = false;
  settings.debugHud = true;
  settings.librarySelection.filter = MusicFilter::Bga;
  settings.librarySelection.songKey = "sample";
  settings.decorations.paths[0].clear();
  settings.packageOrder = {"pack.b", "pack.a"};
  settings.standaloneSongOrder = {"single.one"};
  settings.themeOrder = {"dynamix", "custom"};
  settings.enabledThemes = {"dynamix"};
  const Json saved = settings;
  expect(load(saved) == saved, "all saved settings round-trip");

  for (const auto key :
       {"volume", "apFcIndicator", "debugHud", "gameOptions"}) {
    auto partial = saved;
    partial.erase(key);
    auto expected = saved;
    expected[key] = defaults.at(key);
    expect(load(partial) == expected, key);
  }

  for (const auto &[group, key] :
       std::array{std::pair{"gameOptions", "autoMode"},
                  std::pair{"decorations", "characters"},
                  std::pair{"librarySelection", "song"}}) {
    auto partial = saved;
    partial[group].erase(key);
    auto expected = saved;
    expected[group][key] = defaults.at(group).at(key);
    expect(load(partial) == expected, key);
  }

  expect(load({{"volume", 0},
               {"audioOffsetMs", 45},
               {"apFcIndicator", false},
               {"debugHud", true},
               {"gameOptions", {{"autoMode", "full"}, {"judgeMode", "strict"}}},
               {"librarySelection", {{"filter", "bga"}, {"song", "sample"}}},
               {"decorations", {{"characters", ""}}},
               {"packageOrder", {"pack.b", "pack.a"}},
               {"standaloneSongOrder", {"single.one"}},
               {"themeOrder", {"dynamix", "custom"}},
               {"enabledThemes", {"dynamix"}}}) == saved,
         "partial settings preserve explicit zero, false and empty paths");

  expect(
      Json{{"gameplayTheme", "dynamix"}}.get<ViewerSettings>().enabledThemes ==
          std::vector<std::string>{"dynamix"},
      "legacy gameplayTheme migrates into enabledThemes");
  expect(Json{{"gameplayTheme", "default"}}
             .get<ViewerSettings>()
             .enabledThemes.empty(),
         "legacy default gameplayTheme migrates to empty external stack");
  expect(
      Json{{"audioOffsetMs", 999}}.get<ViewerSettings>().audioOffsetMs ==
              maxAudioOffsetMs &&
          Json{{"audioOffsetMs", -999}}.get<ViewerSettings>().audioOffsetMs ==
              minAudioOffsetMs,
      "audioOffsetMs clamps out-of-range values");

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
  auto invalid = saved;
  invalid["gameOptions"]["autoMode"] = "test";
  expect(rejected(invalid), "only full enables full autoplay");
  invalid = saved;
  invalid["gameOptions"]["judgeMode"] = "unknown";
  expect(rejected(invalid), "unknown judge modes are rejected");
  return 0;
}
