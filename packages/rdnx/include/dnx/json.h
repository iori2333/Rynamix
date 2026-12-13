#pragma once

#include <nlohmann/json.hpp>

#include <dnx/resources.h>

namespace dnx {
ResourceId relativeFile(const ResourceId &root, const std::string &path);
nlohmann::json readAnimationJson(const ResourceId &id);
nlohmann::json readJson(const ResourceId &id);
} // namespace dnx
