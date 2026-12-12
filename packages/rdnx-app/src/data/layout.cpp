#include "dnx/layout.h"
#include "dnx/json.h"

namespace dnx {
namespace {
Point point(const nlohmann::json &data) { return {data.at(0), data.at(1)}; }

game::FieldRect rect(const nlohmann::json &data) {
  return {{data.at(0), data.at(1)}, {data.at(2), data.at(3)}};
}
} // namespace

void Layout::load(const ResourceId &file) {
  const auto data = readJson(file);
  pianoWidth = data.at("pianoWidth");
  pianoLine = rect(data.at("pianoLine"));
  sideLine = rect(data.at("sideLine"));
  beatGlow = rect(data.at("beatGlow"));
  bottomShade = rect(data.at("bottomShade"));
  sideShade = rect(data.at("sideShade"));
  shadeOpacity = data.at("shadeOpacity");
  mixerSliderSize = point(data.at("mixerSliderSize"));
  const auto &digits = data.at("digits");
  digitSize = point(digits.at("size"));
  digitSpacing = digits.at("spacing");
  pianoTravel = point(data.at("pianoTravel"));
  sideExit = data.at("sideExit");
}
} // namespace dnx
