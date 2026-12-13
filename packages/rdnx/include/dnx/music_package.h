#pragma once
#include "dnx/chart.h"
#include <nlohmann/json.hpp>
#include <span>

namespace dnx {
SongEntry readSongEntry(const nlohmann::json &data,
                        std::optional<std::size_t> packageIndex = std::nullopt);
void loadMusicPackage(Library &library, const ResourceId &manifest,
                      bool builtIn);
void loadMusicPackages(Library &library,
                       std::span<const std::filesystem::path> sources);
} // namespace dnx
