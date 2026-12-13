#include <nlohmann/json.hpp>

#include <dnx/chart.h>
#include <dnx/json.h>
#include <dnx/platform.h>
#include <dnx/tests/test.h>
#include "test_assets.h"

int testMain() {
  dnx::platform::initialize();
  test::mountAssets();
  const auto &tutorial = test::tutorial;
  const auto data = dnx::readJson(tutorial);
  for (const auto language : dnx::languages) {
    const auto [chart, hints, audio] = dnx::loadTutorial(tutorial, language);
    expect(audio == tutorial.parent() / data.at("audio").get<std::string>(),
           "tutorial music is relative to its definition");
    const auto tag = dnx::languageTag(language);
    expect(chart.songName == data.at("song").at(tag).get<std::string>(),
           "localized tutorial title");
    for (const auto &item : data.at("hints")) {
      expect(hints.at(item.at("bar").get<double>()) ==
                 item.at("text").at(tag).get<std::string>(),
             "localized tutorial hint at its declared start bar");
    }
  }
  return 0;
}
