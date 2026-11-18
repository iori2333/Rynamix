#pragma once
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace dnx {
enum class BgaMeshBlend { Opaque, Add, Screen };

inline bool bgaMeshIsRing(const nlohmann::json &mesh) {
  // Legacy exports included disabled SpawnCircle prefabs. Filter them before
  // allocating or drawing geometry, so existing resource archives are fixed
  // too.
  return mesh.at("surface") == "flat" && mesh.contains("distanceScale");
}

inline BgaMeshBlend bgaMeshBlend(const nlohmann::json &mesh) {
  const auto surface = mesh.at("surface").get<std::string>();
  // Older version-1 exports omitted the ring's Screen blend state. Those
  // distance-scaled flat surfaces all use TunnelScaleMeshSuraceColor.
  const auto blend = mesh.value(
      "blend", surface == "flat" && mesh.contains("distanceScale") ? "screen"
               : surface == "glow"                                 ? "add"
                                                                   : "opaque");
  if (blend == "opaque") {
    return BgaMeshBlend::Opaque;
  }
  if (blend == "add") {
    return BgaMeshBlend::Add;
  }
  if (blend == "screen") {
    return BgaMeshBlend::Screen;
  }
  throw std::invalid_argument("Unsupported BGA mesh blend: " + blend);
}
} // namespace dnx
