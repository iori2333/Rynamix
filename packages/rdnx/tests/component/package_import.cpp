#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <dnx/app_state.h>
#include <dnx/content_flow.h>
#include <dnx/package_import.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/tests/fixtures.h>
#include <dnx/tests/test.h>
#include "test_assets.h"

namespace {
void writeZip(
    const std::filesystem::path &path,
    std::span<const std::pair<std::string_view, std::string_view>> entries) {
  std::vector<std::uint8_t> out;
  auto push16 = [&](std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xff));
    out.push_back(static_cast<std::uint8_t>((v >> 8) & 0xff));
  };
  auto push32 = [&](std::uint32_t v) {
    push16(static_cast<std::uint16_t>(v & 0xffff));
    push16(static_cast<std::uint16_t>((v >> 16) & 0xffff));
  };
  struct Central {
    std::string_view name;
    std::uint32_t crc;
    std::uint32_t size;
    std::uint32_t offset;
  };
  std::vector<Central> central;
  for (const auto &[name, data] : entries) {
    const auto offset = static_cast<std::uint32_t>(out.size());
    const auto bytes = std::span(
        reinterpret_cast<const std::uint8_t *>(data.data()), data.size());
    const auto crc = dnx::platform::crc32(bytes);
    const auto size = static_cast<std::uint32_t>(data.size());
    push32(0x04034b50);
    push16(20);
    push16(0);
    push16(0);
    push16(0);
    push16(0);
    push32(crc);
    push32(size);
    push32(size);
    push16(static_cast<std::uint16_t>(name.size()));
    push16(0);
    out.insert(out.end(), name.begin(), name.end());
    out.insert(out.end(), data.begin(), data.end());
    central.push_back({name, crc, size, offset});
  }
  const auto centralOffset = static_cast<std::uint32_t>(out.size());
  for (const auto &entry : central) {
    push32(0x02014b50);
    push16(20);
    push16(20);
    push16(0);
    push16(0);
    push16(0);
    push16(0);
    push32(entry.crc);
    push32(entry.size);
    push32(entry.size);
    push16(static_cast<std::uint16_t>(entry.name.size()));
    push16(0);
    push16(0);
    push16(0);
    push16(0);
    push32(0);
    push32(entry.offset);
    out.insert(out.end(), entry.name.begin(), entry.name.end());
  }
  const auto centralSize =
      static_cast<std::uint32_t>(out.size()) - centralOffset;
  push32(0x06054b50);
  push16(0);
  push16(0);
  push16(static_cast<std::uint16_t>(central.size()));
  push16(static_cast<std::uint16_t>(central.size()));
  push32(centralSize);
  push32(centralOffset);
  push16(0);

  std::ofstream stream(path, std::ios::binary | std::ios::trunc);
  stream.write(reinterpret_cast<const char *>(out.data()),
               static_cast<std::streamsize>(out.size()));
}
} // namespace

int testMain() {
  dnx::platform::initialize();
  test::mountAssets();
  using namespace dnx;
  test::TempDirectory temporary;
  const auto musicDirectory = temporary.path / "music-packages";
  const auto themeDirectory = temporary.path / "themes";
  const std::filesystem::path musicFixtures(DNX_MUSIC_FIXTURES);
  const std::filesystem::path themeFixtures(DNX_THEME_FIXTURES);

  const std::string packageZip =
      pathToUtf8(musicFixtures / "external" / "external.one.zip");
  const std::string singleZip =
      pathToUtf8(musicFixtures / "singles" / "standalone.zip");
  const std::string corruptZip = pathToUtf8(musicFixtures / "corrupt.zip");
  const std::string themeZip = pathToUtf8(themeFixtures / "archive.zip");

  Library library;
  const std::vector<std::string> musicSources{packageZip, singleZip, corruptZip,
                                              themeZip};
  const auto music = importMusicArchives(library, musicSources, musicDirectory);
  expect(
      music.imported.size() == 2 && music.errors.size() == 2,
      "music import accepts packages and singles and rejects other archives");
  expect(library.packages.size() == 1 &&
             library.packages.front().id == "external.one" &&
             library.songs.size() == 3,
         "imported music joins the library under its final namespace");
  expect(std::filesystem::is_regular_file(musicDirectory / "external.one" /
                                          "package.json") &&
             std::filesystem::is_regular_file(musicDirectory / "same-song-id" /
                                              "song.json") &&
             resources().exists(ResourceId("external.one/package.json")),
         "archives are extracted to their ID directories and mounted");
  const auto duplicate = importMusicArchives(
      library, std::vector<std::string>{packageZip, singleZip}, musicDirectory);
  expect(duplicate.imported.empty() && duplicate.errors.size() == 2,
         "re-importing installed packages and singles fails without replacing");

  // Edge cases: non-ZIP extension, reserved VFS namespaces, empty song ID,
  // Windows reserved device name, and reserved default theme ID.
  const auto crafted = temporary.path / "crafted";
  std::filesystem::create_directories(crafted);
  const auto notAZip = crafted / "pack.txt";
  {
    std::ofstream file(notAZip);
    file << "not a zip";
  }
  const auto reservedPkg = crafted / "reserved.zip";
  const std::pair<std::string_view, std::string_view> reservedPkgFiles[] = {
      {"package.json",
       R"({"id":"themes","name":"Bad","author":"A","version":"1","songs":[]})"}};
  writeZip(reservedPkg, reservedPkgFiles);

  const auto deviceNamePkg = crafted / "con.zip";
  const std::pair<std::string_view, std::string_view> deviceNamePkgFiles[] = {
      {"package.json",
       R"({"id":"CON","name":"Bad","author":"A","version":"1","songs":[]})"}};
  writeZip(deviceNamePkg, deviceNamePkgFiles);

  const auto emptySongId = crafted / "empty-song.zip";
  const std::pair<std::string_view, std::string_view> emptySongIdFiles[] = {
      {"song.json",
       R"({"id":"","name":"Empty","author":"A","genre":"G","cover":"c.png","audio":"a.ogg","preview":"p.ogg","bpm":120,"duration":60,"charts":[{"id":"m1","file":"m1.json","difficulty":"NORMAL","level":5}]})"}};
  writeZip(emptySongId, emptySongIdFiles);

  const auto badMusic = importMusicArchives(
      library,
      std::vector<std::string>{pathToUtf8(notAZip), pathToUtf8(reservedPkg),
                               pathToUtf8(deviceNamePkg),
                               pathToUtf8(emptySongId)},
      musicDirectory);
  expect(badMusic.imported.empty() && badMusic.errors.size() == 4,
         "music import rejects non-zip, reserved namespaces, device names, and "
         "empty song IDs");
  expect(!std::filesystem::exists(musicDirectory / "themes") &&
             !std::filesystem::exists(musicDirectory / "song"),
         "rejected music archives leave no directories behind");

  ThemeCatalog themes = loadThemes(themeDirectory);
  const auto defaultThemeZip = crafted / "default-theme.zip";
  const std::pair<std::string_view, std::string_view> defaultThemeFiles[] = {
      {"theme.json",
       R"({"formatVersion":1,"id":"default","name":"Default","author":"A","version":"1"})"}};
  writeZip(defaultThemeZip, defaultThemeFiles);

  const auto hiddenThemeZip = crafted / "hidden-theme.zip";
  const std::pair<std::string_view, std::string_view> hiddenThemeFiles[] = {
      {"theme.json",
       R"({"formatVersion":1,"id":".hidden","name":"Hidden","author":"A","version":"1"})"}};
  writeZip(hiddenThemeZip, hiddenThemeFiles);

  const std::vector<std::string> themeSources{
      packageZip, themeZip, pathToUtf8(defaultThemeZip),
      pathToUtf8(hiddenThemeZip), pathToUtf8(notAZip)};
  const auto theme = importThemeArchives(themes, themeSources, themeDirectory);
  expect(theme.imported.size() == 1 && theme.errors.size() == 4,
         "theme import accepts valid themes and rejects music, default/hidden "
         "IDs, and non-zip files");
  expect(themes.entries.size() == 2 && themes.entries.back().id == "archive" &&
             std::filesystem::is_regular_file(themeDirectory / "archive" /
                                              "theme.json"),
         "an imported theme is extracted and appended to the catalog");
  const auto duplicateTheme = importThemeArchives(
      themes, std::vector<std::string>{themeZip}, themeDirectory);
  expect(duplicateTheme.imported.empty() && duplicateTheme.errors.size() == 1,
         "re-importing an installed theme fails without replacing it");

  const auto builtin = temporary.path / "builtin";
  std::filesystem::create_directories(builtin / "packages");
  {
    std::ofstream index{builtin / "packages" / "index.json"};
    index << R"({"version":3,"packages":[]})";
  }
  resources().mount(builtin);
  AppState state;
  state.library = std::move(library);
  state.themes = std::move(themes);
  ContentFlow content;
  content.configure(musicDirectory, themeDirectory,
                    ResourceId{"packages/index.json"});
  expect(!content.isDeletable(state, ContentKind::Music, "builtin") &&
             content.isDeletable(state, ContentKind::Music, "external.one") &&
             content.isDeletable(state, ContentKind::Song, "same-song-id") &&
             !content.isDeletable(state, ContentKind::Song, "external.one") &&
             !content.isDeletable(state, ContentKind::Theme, defaultThemeId) &&
             content.isDeletable(state, ContentKind::Theme, "archive"),
         "only external packages, standalone songs, and themes are deletable");
  const auto removedMusic =
      content.remove(state, ContentKind::Music, "external.one");
  expect(!removedMusic.notice && removedMusic.musicChanged &&
             !std::filesystem::exists(musicDirectory / "external.one") &&
             std::ranges::none_of(state.library.packages,
                                  [](const auto &package) {
                                    return package.id == "external.one";
                                  }),
         "removing an external package deletes its files and reloads content");
  const auto removedSong =
      content.remove(state, ContentKind::Song, "same-song-id");
  expect(!removedSong.notice && removedSong.musicChanged &&
             !std::filesystem::exists(musicDirectory / "same-song-id") &&
             state.library.songs.empty(),
         "removing a standalone song deletes its files and reloads content");
  const auto removedTheme =
      content.remove(state, ContentKind::Theme, "archive");
  expect(
      !removedTheme.notice && removedTheme.themesChanged &&
          !std::filesystem::exists(themeDirectory / "archive") &&
          state.themes.entries.size() == 1,
      "removing an external theme deletes its files and reloads the catalog");
  return 0;
}
