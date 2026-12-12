#include "dnx/library_selection.h"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace dnx {
namespace {
constexpr std::array<std::string_view, 6> filterNames{
    "all", "built-in", "external", "package", "singles", "bga"};
}
void to_json(nlohmann::json &data, const LibrarySelection &selection) {
  data = {{"filter", filterNames.at(std::to_underlying(selection.filter))},
          {"package", selection.packageId},
          {"song", selection.songKey},
          {"chart", selection.chartId}};
}
void from_json(const nlohmann::json &input, LibrarySelection &selection) {
  nlohmann::json data = LibrarySelection{};
  data.update(input);
  const auto name = data.at("filter").get<std::string>();
  const auto filter = std::ranges::find(filterNames, name);
  if (filter == filterNames.end()) {
    throw std::invalid_argument("Unknown music filter: " + name);
  }
  selection.filter = static_cast<MusicFilter>(filter - filterNames.begin());
  data.at("package").get_to(selection.packageId);
  data.at("song").get_to(selection.songKey);
  data.at("chart").get_to(selection.chartId);
}
} // namespace dnx
