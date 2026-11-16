#pragma once
#include <filesystem>
#include <nlohmann/json.hpp>

namespace dnx {
nlohmann::json readJson(const std::filesystem::path& file);
}
