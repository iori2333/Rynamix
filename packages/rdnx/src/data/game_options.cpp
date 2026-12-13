#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include <dnx/game_options.h>

namespace dnx {
namespace {
constexpr std::array<std::string_view, 3> judgeModes{"default", "fixed",
                                                     "strict"};
}

AutoMode parseAutoMode(std::string_view name) {
  if (name == "off") {
    return AutoMode::Off;
  }
  if (name == "l") {
    return AutoMode::LeftAuto;
  }
  if (name == "r") {
    return AutoMode::RightAuto;
  }
  if (name == "lr") {
    return AutoMode::LeftRightAuto;
  }
  if (name == "full") {
    return AutoMode::FullAuto;
  }
  throw std::invalid_argument("Auto mode must be off, l, r, lr or full");
}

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
      {"judgeMode", judgeModes.at(std::to_underlying(options.judgeMode))}};
}

void from_json(const nlohmann::json &input, GameOptions &options) {
  nlohmann::json data = GameOptions{};
  data.update(input);
  data.at("bleed").get_to(options.bleed);
  data.at("characterHealth").get_to(options.characterHealth);
  data.at("mirror").get_to(options.mirror);
  data.at("narrow").get_to(options.narrow);
  data.at("accel").get_to(options.accel);
  options.backgroundDisplay =
      parseBackgroundDisplay(data.at("backgroundDisplay").get<std::string>());
  options.autoplay.mode = parseAutoMode(data.at("autoMode").get<std::string>());
  const auto name = data.at("judgeMode").get<std::string>();
  const auto mode = std::ranges::find(judgeModes, name);
  if (mode == judgeModes.end()) {
    throw std::invalid_argument("Unknown judge mode: " + name);
  }
  options.judgeMode = static_cast<JudgeMode>(mode - judgeModes.begin());
}
} // namespace dnx
