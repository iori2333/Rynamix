#pragma once

#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

namespace dnx {
enum class MusicFilter { All, BuiltIn, External, Package, Singles, Bga };

struct LibrarySelection {
  MusicFilter filter = MusicFilter::All;
  std::string packageId;
  std::string songKey;
  std::string chartId;
  bool operator==(const LibrarySelection &) const = default;
};

void to_json(nlohmann::json &data, const LibrarySelection &selection);
void from_json(const nlohmann::json &data, LibrarySelection &selection);

struct SongEntry;
struct Library;
bool matchesMusicFilter(const SongEntry &song, const Library &library,
                        MusicFilter filter, std::string_view packageId = {});
} // namespace dnx
