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

  const auto &flash = data.at("hitFlash");
  for (std::size_t i = 0; i < hitFlash.sizes.size(); ++i) {
    hitFlash.sizes[i] = point(flash.at("sizes").at(i));
  }
  flash.at("pianoYOffsets").get_to(hitFlash.pianoYOffsets);
  flash.at("padXOffsets").get_to(hitFlash.padXOffsets);
  hitFlash.padYOffset = flash.at("padYOffset");
  hitFlash.mixerSize = point(flash.at("mixerSize"));
  hitFlash.mixerPivot = point(flash.at("mixerPivot"));
}

float Layout::pianoLineCoreTop() const {
  constexpr float coreHalfWidth = .085f;
  return pianoLine.center.y + coreHalfWidth * pianoLine.size.y;
}

float Layout::sideLineCoreInnerX() const {
  constexpr float coreHalfWidth = 10.f / 156.f;
  return sideLine.center.x - coreHalfWidth * sideLine.size.x;
}

NoteMovement Layout::pianoMovement() const {
  return {{0, pianoTravel_.x},
          {0, pianoLine.center.y},
          {0, pianoTravel_.y},
          2.f,
          1.5f};
}

NoteMovement Layout::sideMovement(bool hold) const {
  const auto travel = [hold](float x) {
    return hold ? Point{0, -x} : Point{x, 0};
  };
  return {{0, 0}, travel(sideLine.center.x), travel(sideExit_), 1.79f, 1.5f};
}
} // namespace dnx
