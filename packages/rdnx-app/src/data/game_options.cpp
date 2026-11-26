#include "dnx/game_options.h"
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace dnx {
NLOHMANN_JSON_SERIALIZE_ENUM(JudgeMode,
                             {{JudgeMode::Default, "default"},
                              {JudgeMode::Fixed, "fixed"},
                              {JudgeMode::Strict, "strict"}})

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
  throw std::invalid_argument("Background display must be bga, image or off");
}
void to_json(nlohmann::json &data, const GameOptions &options) {
  const auto autoModeValue = [](AutoMode mode) {
    switch (mode) {
    case AutoMode::Off:
      return "off";
    case AutoMode::LeftAuto:
      return "l";
    case AutoMode::RightAuto:
      return "r";
    case AutoMode::LeftRightAuto:
      return "lr";
    case AutoMode::FullAuto:
      return "full";
    }
    std::unreachable();
  };
  data = {
      {"bleed", options.bleed},
      {"characterHealth", options.characterHealth},
      {"mirror", options.mirror},
      {"narrow", options.narrow},
      {"accel", options.accel},
      {"backgroundDisplay", backgroundDisplayValue(options.backgroundDisplay)},
      {"autoMode", autoModeValue(options.autoplay.mode)},
      {"judgeMode", options.judgeMode},
      {"preferClosestTapInLane", options.preferClosestTapInLane},
      {"preferBottomInOverlap", options.preferBottomInOverlap}};
}
void from_json(const nlohmann::json &data, GameOptions &options) {
  data.at("bleed").get_to(options.bleed);
  options.characterHealth = data.value("characterHealth", true);
  data.at("mirror").get_to(options.mirror);
  data.at("narrow").get_to(options.narrow);
  options.accel = data.value("accel", false);
  options.backgroundDisplay = parseBackgroundDisplay(
      data.value("backgroundDisplay", std::string("bga")));
  options.autoplay.mode =
      parseAutoMode(data.value("autoMode", std::string("full")));
  options.judgeMode = data.value("judgeMode", JudgeMode::Default);
  options.preferClosestTapInLane = data.value("preferClosestTapInLane", true);
  options.preferBottomInOverlap =
      data.contains("preferBottomInOverlap")
          ? data.at("preferBottomInOverlap").get<bool>()
          : data.contains("preferClosestNote") &&
                !data.at("preferClosestNote").get<bool>();
}
} // namespace dnx
