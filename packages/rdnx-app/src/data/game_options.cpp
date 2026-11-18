#include "dnx/game_options.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace dnx {
std::string_view backgroundDisplayValue(BackgroundDisplay display) {
  switch (display) {
  case BackgroundDisplay::Bga:
    return "bga";
  case BackgroundDisplay::Image:
    return "image";
  case BackgroundDisplay::Off:
    return "off";
  }
  std::unreachable();
}
BackgroundDisplay parseBackgroundDisplay(std::string_view value) {
  for (const auto display : backgroundDisplays) {
    if (backgroundDisplayValue(display) == value) {
      return display;
    }
  }
  throw std::invalid_argument(
      "Background display must be bga, image or off");
}
void to_json(nlohmann::json &data, const GameOptions &options) {
  data = {{"bleed", options.bleed},
          {"mirror", options.mirror},
          {"narrow", options.narrow},
          {"backgroundDisplay",
           backgroundDisplayValue(options.backgroundDisplay)},
          {"autoMode",
           options.autoplay.mode == AutoMode::FullAuto ? "full" : "test"},
          {"testSeed", options.autoplay.testSeed},
          {"testWeights", options.autoplay.testWeights}};
}
void from_json(const nlohmann::json &data, GameOptions &options) {
  data.at("bleed").get_to(options.bleed);
  data.at("mirror").get_to(options.mirror);
  data.at("narrow").get_to(options.narrow);
  options.backgroundDisplay = parseBackgroundDisplay(
      data.value("backgroundDisplay", std::string("bga")));
  options.autoplay.mode = parseAutoMode(data.at("autoMode").get<std::string>());
  data.at("testSeed").get_to(options.autoplay.testSeed);
  data.at("testWeights").get_to(options.autoplay.testWeights);
}
} // namespace dnx
