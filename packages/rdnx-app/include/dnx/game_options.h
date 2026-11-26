#pragma once
#include "dnx/chart_modifiers.h"
#include "dnx/judgment.h"
#include <array>
#include <nlohmann/json.hpp>
#include <string_view>

namespace dnx {
enum class BackgroundDisplay { Bga, Image, Off };
inline constexpr std::array backgroundDisplays{
    BackgroundDisplay::Bga, BackgroundDisplay::Image, BackgroundDisplay::Off};
std::string_view backgroundDisplayValue(BackgroundDisplay display);
BackgroundDisplay parseBackgroundDisplay(std::string_view value);
constexpr TextId judgeModeText(JudgeMode mode) {
  switch (mode) {
  case JudgeMode::Fixed:
    return TextId::JudgeFixed;
  case JudgeMode::Strict:
    return TextId::JudgeStrict;
  default:
    return TextId::JudgeDefault;
  }
}

struct GameOptions {
  bool bleed = false;
  bool characterHealth = true;
  bool mirror = false;
  NarrowMode narrow = NarrowMode::Off;
  bool accel = false;
  BackgroundDisplay backgroundDisplay = BackgroundDisplay::Bga;
  AutoPlayOptions autoplay;
  JudgeMode judgeMode = JudgeMode::Default;
  bool preferBottomInOverlap = false;
  bool originalFrameJudgment = false;
};
void to_json(nlohmann::json &data, const GameOptions &options);
void from_json(const nlohmann::json &data, GameOptions &options);
} // namespace dnx
