#pragma once
#include "dnx/chart.h"
#include <nlohmann/json.hpp>
#include <span>

namespace dnx {
SongEntry readSongEntry(const nlohmann::json &data,
                        std::optional<std::size_t> packageIndex = std::nullopt);
void loadMusicPackages(Library &library,
                       std::span<const std::filesystem::path> sources,
                       std::vector<PackageError> *errors = nullptr);
} // namespace dnx
