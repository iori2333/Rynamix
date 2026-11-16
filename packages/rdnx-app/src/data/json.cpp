#include "dnx/json.h"
#include "dnx/platform.h"

namespace dnx {
nlohmann::json readJson(const std::filesystem::path &file) {
  const auto bytes = platform::readFile(file);
  return nlohmann::json::parse(bytes.begin(), bytes.end());
}
} // namespace dnx
