#include "dnx/layout.h"
#include "dnx/json.h"

namespace dnx {
namespace {
Point point(const nlohmann::json &data) { return {data.at(0), data.at(1)}; }

FieldRect rect(const nlohmann::json &data) {
  return {{data.at(0), data.at(1)}, {data.at(2), data.at(3)}};
}
} // namespace

void Layout::load(const ResourceId &file) {
  const auto data = readJson(file);
  pianoWidth_ = data.at("pianoWidth");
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
  pianoTravel_ = point(data.at("pianoTravel"));
  sideExit_ = data.at("sideExit");
}

NoteMovement Layout::movement(NoteSide side, ScrollTiming timing) const {
  if (side == NoteSide::Center)
    return {{pianoLine.center.x, pianoTravel_.x},
            pianoLine.center,
            {pianoLine.center.x, pianoTravel_.y},
            timing};
  const auto sidePoint = [&](float x) {
    return Point{side == NoteSide::Left ? canvas::mirrorX(x) : x,
                 sideLine.center.y};
  };
  return {sidePoint(canvas::centerX), sidePoint(sideLine.center.x),
          sidePoint(sideExit_), timing};
}
} // namespace dnx
