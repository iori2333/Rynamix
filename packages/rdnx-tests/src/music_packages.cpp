#include "dnx/music_package.h"
#include "dnx/platform.h"
#include <algorithm>
#include <print>
#include <stdexcept>
#include <unordered_set>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
} // namespace
int main() try {
  using namespace dnx;
  const std::filesystem::path fixtures(DNX_MUSIC_FIXTURES);
  resources().useSource(fixtures / "builtin");
  auto library = loadLibrary(ResourceId("packages/index.json"));
  const auto sources = platform::discoverMusicPackages(fixtures / "external");
  expect(sources.size() == 2,
         "discovery selects music archives and manifest directories");
  loadMusicPackages(library, sources);
  expect(library.packages.size() == 3 && library.songs.size() == 4,
         "startup merges built-in and external package catalogs");
  expect(library.packages[0].builtIn && !library.packages[1].builtIn &&
             library.packages[2].version == "2.0",
         "package identity and origin remain explicit");
  for (const auto &song : library.songs) {
    const auto chart = loadChart(library.resolve(song, song.charts[0].file));
    expect(chart.songName == song.name,
           "overlapping file and song IDs resolve within their own packages");
  }
  std::unordered_set<std::string> keys;
  for (const auto &song : library.songs) {
    keys.insert(library.songKey(song));
  }
  expect(keys.size() == library.songs.size() &&
             keys.contains("external.one/same-song-id") &&
             keys.contains("external.two/same-song-id"),
         "package-qualified song IDs remain unique across packages");
  expect(library.packages[1].songsRoot == ResourceId("external.one/songs"),
         "the package ID is the external resource namespace");
  const auto count = [&](std::string_view id) {
    return std::ranges::count_if(library.songs, [&](const auto &song) {
      return matchesMusicFilter(
          song, library, id.empty() ? MusicFilter::All : MusicFilter::Package,
          id);
    });
  };
  expect(count({}) == 4 && count("external.one") == 2 &&
             count("external.two") == 1 && count("builtin") == 1,
         "package filtering selects whole groups and supports all songs");
  expect(std::ranges::count_if(library.songs,
                               [&](const auto &song) {
                                 return matchesMusicFilter(
                                     song, library, MusicFilter::BuiltIn);
                               }) == 1 &&
             std::ranges::count_if(library.songs,
                                   [&](const auto &song) {
                                     return matchesMusicFilter(
                                         song, library, MusicFilter::External);
                                   }) == 3,
         "general built-in and external filters select their complete groups");
  expect(
      platform::discoverMusicPackages(fixtures / "new-empty-directory").empty(),
      "a new external directory starts empty");
  const auto preferred =
      platform::discoverMusicPackages(fixtures / "precedence");
  expect(preferred.size() == 2 &&
             std::ranges::all_of(preferred,
                                 [](const auto &source) {
                                   return std::filesystem::is_directory(source);
                                 }),
         "directories suppress matching ZIP files regardless of enumeration "
         "order");
  expect(platform::musicPackageId(fixtures / "precedence/literal.zip") ==
             "literal.zip",
         "a ZIP-named directory keeps its full package ID");
  loadMusicPackages(library, preferred);
  const auto directorySong =
      std::ranges::find_if(library.songs, [&](const auto &song) {
        return library.songKey(song) == "priority/same-song-id";
      });
  expect(directorySong != library.songs.end() &&
             directorySong->name == "Directory Wins",
         "directory metadata takes precedence over archive metadata");
  bool absent = false;
  try {
    (void)resources().read(
        ResourceId("priority/songs/same-song-id/only-in-zip.bin"));
  } catch (const std::runtime_error &) {
    absent = true;
  }
  expect(absent,
         "missing directory resources never fall through to a suppressed ZIP");
  const auto packageCount = library.packages.size();
  loadMusicPackages(library,
                    platform::discoverMusicPackages(fixtures / "singles"));
  expect(library.packages.size() == packageCount,
         "standalone songs never create synthetic packages");
  const auto single =
      std::ranges::find_if(library.songs, [&](const auto &song) {
        return library.songKey(song) == "same-song-id";
      });
  expect(
      single != library.songs.end() && !single->packageIndex &&
          single->name == "Standalone Song",
      "standalone identity uses its own ID even when package songs share it");
  expect(loadChart(library.resolve(*single, single->charts.front().file))
                     .songName == single->name &&
             !resources()
                  .read(library.resolve(*single,
                                        single->charts.front().media.audio))
                  .empty(),
         "single ZIP chart and audio resolve relative to its own root");
  expect(matchesMusicFilter(*single, library, MusicFilter::All) &&
             matchesMusicFilter(*single, library, MusicFilter::External) &&
             matchesMusicFilter(*single, library, MusicFilter::Singles) &&
             !matchesMusicFilter(*single, library, MusicFilter::BuiltIn) &&
             !matchesMusicFilter(*single, library, MusicFilter::Package,
                                 "external.one"),
         "standalone songs appear only in all, external and singles filters");
  expect(std::ranges::count_if(library.songs,
                               [&](const auto &song) {
                                 return matchesMusicFilter(
                                     song, library, MusicFilter::Singles);
                               }) == 2,
         "single directory and ZIP are both discovered");
  std::println(
      "music package discovery, merge, namespace isolation and filters passed");
} catch (const std::exception &error) {
  std::println(stderr, "music package checks failed: {}", error.what());
  return 1;
}
