#pragma once
#include "dnx/chart_modifiers.h"
#include "dnx/judgment.h"
#include <nlohmann/json.hpp>
#include <array>
#include <string_view>

namespace dnx {
enum class BackgroundDisplay { Bga, Image, Off };
inline constexpr std::array backgroundDisplays{BackgroundDisplay::Bga,
                                               BackgroundDisplay::Image,
                                               BackgroundDisplay::Off};
std::string_view backgroundDisplayValue(BackgroundDisplay display);
BackgroundDisplay parseBackgroundDisplay(std::string_view value);

struct GameOptions {
  bool bleed = false;
  bool mirror = false;
  NarrowMode narrow = NarrowMode::Off;
  BackgroundDisplay backgroundDisplay = BackgroundDisplay::Bga;
  AutoPlayOptions autoplay;
};
void to_json(nlohmann::json &data, const GameOptions &options);
void from_json(const nlohmann::json &data, GameOptions &options);
} // namespace dnx
