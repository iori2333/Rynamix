#include <nlohmann/json.hpp>

#include <dnx/chart.h>
#include <dnx/tests/test.h>

namespace {
void checkTutorialHints() {
  using namespace dnx;
  const auto hints = nlohmann::json::parse(R"([
    {"bar":0,"text":{"en":"Start","ja":"A"}},
    {"bar":2.75,"text":{"en":"Next","ja":"B"}}
  ])");
  const TutorialHints english(hints, Language::English);
  const TutorialHints japanese(hints, Language::Japanese);
  expect(english.at(-.1) == "Start" && english.at(2.749) == "Start" &&
             english.at(2.75) == "Next" && english.at(50) == "Next" &&
             japanese.at(2.75) == "B" && japanese.at(0) == "A",
         "localized hints follow fractional bars, including backward seeks");
  for (const auto &bad :
       {R"([])", R"([{"bar":1,"text":{"en":"A"}}])", R"([{"bar":0,"text":{}}])",
        R"([{"bar":0,"text":{"en":"A"}},{"bar":0,"text":{"en":"B"}}])"}) {
    bool rejected = false;
    try {
      TutorialHints invalid(nlohmann::json::parse(bad), Language::English);
    } catch (const std::exception &) {
      rejected = true;
    }
    expect(rejected, "reject missing text and invalid tutorial timelines");
  }
}
} // namespace

int testMain() {
  checkTutorialHints();
  return 0;
}
