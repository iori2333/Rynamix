#include "dnx/json.h"
#include "dnx/platform.h"

namespace dnx {
nlohmann::json readJson(const ResourceId &id) {
  const auto bytes = resources().read(id);
  return nlohmann::json::parse(bytes.begin(), bytes.end());
}
nlohmann::json readJson(const std::filesystem::path &file) {
  const auto bytes = platform::readFile(file);
  return nlohmann::json::parse(bytes.begin(), bytes.end());
}
} // namespace dnx
