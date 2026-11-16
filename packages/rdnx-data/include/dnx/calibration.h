#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>

namespace dnx {
class Calibration {
public:
  void load(const std::filesystem::path &file);
  float offsetFor(std::string_view songId, std::string_view mapId,
                  float authoredOffset) const;

private:
  std::unordered_map<std::string, float> songs_;
  std::unordered_map<std::string, float> maps_;
};
} // namespace dnx
