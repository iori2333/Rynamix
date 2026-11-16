#include "dnx/json.h"
#include <fstream>

namespace dnx {
nlohmann::json readJson(const std::filesystem::path &file) {
  std::ifstream stream(file, std::ios::binary);
  stream.exceptions(std::ios::badbit | std::ios::failbit);
  return nlohmann::json::parse(stream);
}
} // namespace dnx
