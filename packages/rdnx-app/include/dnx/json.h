#pragma once
#include "dnx/resources.h"
#include <filesystem>
#include <nlohmann/json.hpp>

namespace dnx {
ResourceId relativeFile(const ResourceId &root, const std::string &path);
nlohmann::json readAnimationJson(const ResourceId &id);
nlohmann::json readJson(const ResourceId &id);
nlohmann::json readJson(const std::filesystem::path &file);
} // namespace dnx
