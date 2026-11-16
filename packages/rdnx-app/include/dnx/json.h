#pragma once
#include "dnx/resources.h"
#include <filesystem>
#include <nlohmann/json.hpp>

namespace dnx {
nlohmann::json readJson(const ResourceId &id);
nlohmann::json readJson(const std::filesystem::path &file);
} // namespace dnx
