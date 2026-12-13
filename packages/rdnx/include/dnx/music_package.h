#pragma once

#include <span>

#include <nlohmann/json.hpp>

#include <dnx/chart.h>

namespace dnx {
SongEntry readSongEntry(const nlohmann::json &data,
                        std::optional<std::size_t> packageIndex = std::nullopt);
void loadMusicPackages(Library &library,
                       std::span<const std::filesystem::path> sources,
                       std::vector<PackageError> *errors = nullptr);
} // namespace dnx
