#include "dnx/music_package.h"
#include "dnx/json.h"
#include "dnx/platform.h"
#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>

namespace dnx {
namespace {
template <typename T>
T mediaValue(const nlohmann::json &data, const char *field,
             std::size_t chartIndex) {
  const auto &value = data.at(field);
  if (!value.is_array()) {
    return value.get<T>();
  }
  const auto count = value.size();
  if (count != 1 && count != data.at("charts").size()) {
    throw std::invalid_argument(
        std::format("{}: {} must contain one value or match charts",
                    data.at("id").get<std::string>(), field));
  }
  return value.at(count == 1 ? 0 : chartIndex).get<T>();
}
} // namespace
SongEntry readSongEntry(const nlohmann::json &data, std::size_t packageIndex) {
  SongEntry song;
  data.at("id").get_to(song.id);
  data.at("name").get_to(song.name);
  data.at("author").get_to(song.author);
  data.at("genre").get_to(song.genre);
  song.defaultOrder =
      data.value("defaultOrder", std::numeric_limits<double>::max());
  song.packageIndex = packageIndex;
  for (const auto &entry : data.at("charts")) {
    const auto index = song.charts.size();
    song.charts.push_back({entry.at("file"),
                           entry.at("id"),
                           entry.at("difficulty"),
                           entry.at("level"),
                           {mediaValue<std::string>(data, "cover", index),
                            mediaValue<std::string>(data, "audio", index),
                            mediaValue<std::string>(data, "preview", index),
                            mediaValue<float>(data, "bpm", index),
                            mediaValue<double>(data, "duration", index)}});
  }
  return song;
}
void loadMusicPackage(Library &library, const ResourceId &manifest,
                      bool builtIn) {
  const auto data = readJson(manifest);
  const auto id = data.at("id").get<std::string>();
  if (!builtIn && id != manifest.parent().path()) {
    throw std::invalid_argument(
        "Music package ID must match its directory or ZIP filename: " + id);
  }
  if (std::ranges::find(library.packages, id, &MusicPackage::id) !=
      library.packages.end()) {
    throw std::invalid_argument("Duplicate music package ID: " + id);
  }
  const auto packageIndex = library.packages.size();
  const auto songsRoot = manifest.parent() / "songs";
  library.packages.push_back({id, data.at("name"), data.at("author"),
                              data.at("version"), songsRoot, builtIn});
  for (const auto &songId : data.at("songs")) {
    library.songs.push_back(readSongEntry(
        readJson(songsRoot / songId.get<std::string>() / "song.json"),
        packageIndex));
  }
}
void loadMusicPackages(Library &library,
                       std::span<const std::filesystem::path> sources) {
  for (const auto &source : sources) {
    const auto root = ResourceId(platform::musicPackageId(source));
    resources().mount(source, root);
    loadMusicPackage(library, root / "package.json", false);
  }
}
bool matchesMusicFilter(const SongEntry &song, const Library &library,
                        MusicFilter filter, std::string_view packageId) {
  const auto &package = library.packages.at(song.packageIndex);
  switch (filter) {
  case MusicFilter::All:
    return true;
  case MusicFilter::BuiltIn:
    return package.builtIn;
  case MusicFilter::External:
    return !package.builtIn;
  case MusicFilter::Package:
    return package.id == packageId;
  }
  std::unreachable();
}
} // namespace dnx
