#pragma once
#include "dnx/render/color.h"
#include <array>
#include <string>

namespace dnx::ui {
struct HudLabel {
  std::string text;
  render::Color color;
};
struct ModeSummary {
  HudLabel status;
  std::array<HudLabel, 4> options;
};
} // namespace dnx::ui
