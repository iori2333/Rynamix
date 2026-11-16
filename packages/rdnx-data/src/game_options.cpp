#include "dnx/game_options.h"
#include <nlohmann/json.hpp>

namespace dnx {
void to_json(nlohmann::json &data, const GameOptions &options) {
  data = {{"bleed", options.bleed},
          {"mirror", options.mirror},
          {"narrow", options.narrow},
          {"autoMode",
           options.autoplay.mode == AutoMode::FullAuto ? "full" : "test"},
          {"testSeed", options.autoplay.testSeed},
          {"testWeights", options.autoplay.testWeights}};
}
void from_json(const nlohmann::json &data, GameOptions &options) {
  data.at("bleed").get_to(options.bleed);
  data.at("mirror").get_to(options.mirror);
  data.at("narrow").get_to(options.narrow);
  options.autoplay.mode = parseAutoMode(data.at("autoMode").get<std::string>());
  data.at("testSeed").get_to(options.autoplay.testSeed);
  data.at("testWeights").get_to(options.autoplay.testWeights);
}
} // namespace dnx
