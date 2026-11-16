#pragma once
#include "dnx/chart_modifiers.h"
#include "dnx/judgment.h"
#include <nlohmann/json.hpp>

namespace dnx {
struct GameOptions {
  bool bleed = false;
  bool mirror = false;
  NarrowMode narrow = NarrowMode::Off;
  AutoPlayOptions autoplay;
};
void to_json(nlohmann::json &data, const GameOptions &options);
void from_json(const nlohmann::json &data, GameOptions &options);
} // namespace dnx
