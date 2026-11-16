#include "dnx/calibration.h"
#include "dnx/json.h"
#include <limits>

namespace dnx {
void Calibration::load(const std::filesystem::path &file) {
  const auto data = readJson(file);
  auto readOffsets = [](const auto &input, auto &output) {
    output.clear();
    for (const auto &[id, value] : input.items()) {
      // JSON null carries the original asset's IEEE NaN (tutorial entries).
      output.emplace(id, value.is_null()
                             ? std::numeric_limits<float>::quiet_NaN()
                             : value.template get<float>());
    }
  };
  readOffsets(data.at("songs"), songs_);
  readOffsets(data.at("maps"), maps_);
}
float Calibration::offsetFor(std::string_view songId, std::string_view mapId,
                             float authoredOffset) const {
  // CMapPlayer.setMapAsset @ 0x1453378..0x14533D4: replacements, not additions.
  float offset = authoredOffset;
  if (const auto song = songs_.find(std::string(songId));
      song != songs_.end()) {
    offset = song->second;
  }
  if (const auto map = maps_.find(std::string(mapId)); map != maps_.end()) {
    offset = map->second;
  }
  return offset;
}
} // namespace dnx
