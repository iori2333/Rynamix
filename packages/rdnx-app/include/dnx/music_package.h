#pragma once
#include "dnx/chart.h"
#include "dnx/library_selection.h"
#include <nlohmann/json.hpp>
#include <span>

namespace dnx {
SongEntry readSongEntry(const nlohmann::json &data,
                        std::optional<std::size_t> packageIndex = std::nullopt);
void loadMusicPackage(Library &library, const ResourceId &manifest,
                      bool builtIn);
void loadMusicPackages(Library &library,
                       std::span<const std::filesystem::path> sources);
bool matchesMusicFilter(const SongEntry &song, const Library &library,
                        MusicFilter filter, std::string_view packageId = {});
} // namespace dnx
