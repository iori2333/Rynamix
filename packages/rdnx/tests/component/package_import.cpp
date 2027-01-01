#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <thread>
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
      library, std::vector<std::string>{singleZip}, musicDirectory);
  expect(duplicate.imported.empty() && duplicate.errors.size() == 1,
         "re-importing an installed single fails without replacing it under "
         "Reject policy");

  // Craft newer/same/older package and standalone song archives for overwrite
  // policy checks.
  const auto crafted = temporary.path / "crafted";
  std::filesystem::create_directories(crafted);
  const auto makePkgZip = [&](const std::filesystem::path &out,
                              std::string_view id, std::string_view name,
                              int version) {
    const std::string pkgJson = std::string(R"({"formatVersion":1,"id":")") +
                                std::string(id) + R"(","name":")" +
                                std::string(name) +
                                R"(","author":"Tester","version":)" +
                                std::to_string(version) + R"(,"songs":[]})";
    const std::pair<std::string_view, std::string_view> entries[] = {
        {"package.json", pkgJson}};
    writeZip(out, entries);
  };
  const auto makeSongZip = [&](const std::filesystem::path &out,
                               std::string_view id, std::string_view name,
                               int version) {
    std::string songJson =
        std::string(R"({"formatVersion":1,"id":")") + std::string(id) +
        R"(","name":")" + std::string(name) +
        R"(","author":"Tester","genre":"Test","cover":"c.png","audio":"a.ogg","preview":"p.ogg","bpm":120,"duration":60)";
    if (version >= 0) {
      songJson += R"(,"version":)" + std::to_string(version);
    }
    songJson +=
        R"(,"charts":[{"id":"m1","file":"m1.json","difficulty":"NORMAL","level":5}]})";
    const std::pair<std::string_view, std::string_view> entries[] = {
        {"song.json", songJson}};
    writeZip(out, entries);
  };

  // Package overwrite checks (external.one starts at v1 from fixture).
  const auto pkgSame = crafted / "external.one-same.zip";
  const auto pkgNewer = crafted / "external.one-newer.zip";
  const auto pkgZero = crafted / "external.one-zero.zip";
  makePkgZip(pkgSame, "external.one", "External One Same", 1);
  makePkgZip(pkgNewer, "external.one", "External One v2", 2);
  makePkgZip(pkgZero, "external.one", "External One Invalid", 0);

  const auto promptSamePkg = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(pkgSame)}, musicDirectory,
      OverwritePolicy::Prompt);
  expect(promptSamePkg.imported.empty() && promptSamePkg.errors.empty() &&
             promptSamePkg.overwrites.size() == 1 &&
             promptSamePkg.overwrites.front().isPackage &&
             promptSamePkg.overwrites.front().id == "external.one" &&
             promptSamePkg.overwrites.front().installedVersion == 1 &&
             promptSamePkg.overwrites.front().incomingVersion == 1,
         "same-version package prompts for overwrite without replacing yet");

  const auto promptInvalidPkg = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(pkgZero)}, musicDirectory,
      OverwritePolicy::Prompt);
  expect(promptInvalidPkg.imported.empty() &&
             promptInvalidPkg.overwrites.empty() &&
             promptInvalidPkg.errors.size() == 1,
         "non-positive package version is rejected");

  const auto allowNewerPkg = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(pkgNewer)}, musicDirectory,
      OverwritePolicy::Allow);
  expect(allowNewerPkg.imported.size() == 1 && allowNewerPkg.errors.empty() &&
             allowNewerPkg.libraryReloadRequired &&
             library.packages.size() == 1 &&
             library.packages.front().version == 2 &&
             library.packages.front().name == "External One v2",
         "newer-version package overwrites installed package under Allow");

  const auto promptOlderPkg = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(pkgSame)}, musicDirectory,
      OverwritePolicy::Prompt);
  expect(promptOlderPkg.imported.empty() && promptOlderPkg.overwrites.empty() &&
             promptOlderPkg.errors.size() == 1,
         "older-version package is rejected even under Prompt policy");

  const auto allowDowngradePkg = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(pkgSame)}, musicDirectory,
      OverwritePolicy::Allow);
  expect(allowDowngradePkg.imported.empty() &&
             allowDowngradePkg.errors.size() == 1 &&
             library.packages.front().version == 2,
         "older-version package is rejected even under Allow policy");

  // Standalone single overwrite checks (fixture starts at v1: same v1,
  // newer v2, rejecting older v1 after upgrade and missing/zero version).
  const auto songSame = crafted / "single-same.zip";
  const auto songV2 = crafted / "single-v2.zip";
  const auto songNoVer = crafted / "single-nover.zip";
  makeSongZip(songSame, "same-song-id", "Standalone v1 Same", 1);
  makeSongZip(songV2, "same-song-id", "Standalone v2", 2);
  makeSongZip(songNoVer, "same-song-id", "Standalone Missing Version", -1);

  const auto promptSong = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(songSame)}, musicDirectory,
      OverwritePolicy::Prompt);
  expect(
      promptSong.overwrites.size() == 1 &&
          !promptSong.overwrites.front().isPackage &&
          promptSong.overwrites.front().id == "same-song-id" &&
          promptSong.overwrites.front().installedVersion == 1 &&
          promptSong.overwrites.front().incomingVersion == 1,
      "same-version standalone single prompts to overwrite installed single");
  const auto allowSameSong = importMusicArchives(
      library, std::vector<std::string>{pathToUtf8(songSame)}, musicDirectory,
      OverwritePolicy::Allow);
  expect(allowSameSong.imported.size() == 1 && allowSameSong.errors.empty(),
         "same-version standalone single overwrites installed single");
  const auto allowSongV2 =
      importMusicArchives(library, std::vector<std::string>{pathToUtf8(songV2)},
                          musicDirectory, OverwritePolicy::Allow);
  expect(allowSongV2.imported.size() == 1 && allowSongV2.errors.empty(),
         "newer standalone single overwrites installed single");
  const auto rejectOlderSong = importMusicArchives(
      library,
      std::vector<std::string>{pathToUtf8(songSame), pathToUtf8(songNoVer)},
      musicDirectory, OverwritePolicy::Allow);
  expect(rejectOlderSong.imported.empty() && rejectOlderSong.errors.size() == 2,
         "older and missing-version standalone singles are rejected");

  // Built-in packages can never be overwritten.
  Library builtInLib;
  builtInLib.packages.push_back(
      {"builtin.pack", "Built-in", "Rynamix", 1, ResourceId("b"), true});
  const auto builtInZip = crafted / "builtin.pack.zip";
  makePkgZip(builtInZip, "builtin.pack", "Hijack", 2);
  const auto rejectBuiltIn = importMusicArchives(
      builtInLib, std::vector<std::string>{pathToUtf8(builtInZip)},
      musicDirectory, OverwritePolicy::Allow);
  expect(rejectBuiltIn.imported.empty() && rejectBuiltIn.errors.size() == 1,
         "built-in music packages cannot be overwritten");

  // Edge cases: non-ZIP extension, reserved VFS namespace, empty song ID,
  // and reserved default theme ID.
  const auto notAZip = crafted / "pack.txt";
  {
    std::ofstream file(notAZip);
    file << "not a zip";
  }
  const auto reservedPkg = crafted / "reserved.zip";
  const std::pair<std::string_view, std::string_view> reservedPkgFiles[] = {
      {"package.json",
       R"({"formatVersion":1,"id":"themes","name":"Bad","author":"A","version":1,"songs":[]})"}};
  writeZip(reservedPkg, reservedPkgFiles);

  const auto emptySongId = crafted / "empty-song.zip";
  const std::pair<std::string_view, std::string_view> emptySongIdFiles[] = {
      {"song.json",
       R"({"formatVersion":1,"id":"","name":"Empty","author":"A","version":1,"genre":"G","cover":"c.png","audio":"a.ogg","preview":"p.ogg","bpm":120,"duration":60,"charts":[{"id":"m1","file":"m1.json","difficulty":"NORMAL","level":5}]})"}};
  writeZip(emptySongId, emptySongIdFiles);

  const auto badMusic = importMusicArchives(
      library,
      std::vector<std::string>{pathToUtf8(notAZip), pathToUtf8(reservedPkg),
                               pathToUtf8(emptySongId)},
      musicDirectory);
  expect(badMusic.imported.empty() && badMusic.errors.size() == 3,
         "music import rejects non-zip, reserved namespaces, and empty song "
         "IDs");
  expect(!std::filesystem::exists(musicDirectory / "themes"),
         "rejected music archives leave no directories behind");

  ThemeCatalog themes = loadThemes(themeDirectory);
  const auto defaultThemeZip = crafted / "default-theme.zip";
  const std::pair<std::string_view, std::string_view> defaultThemeFiles[] = {
      {"theme.json",
       R"({"formatVersion":1,"id":"default","name":"Default","author":"A","version":1})"}};
  writeZip(defaultThemeZip, defaultThemeFiles);

  const std::vector<std::string> themeSources{packageZip, themeZip,
                                              pathToUtf8(defaultThemeZip)};
  const auto theme = importThemeArchives(themes, themeSources, themeDirectory);
  expect(theme.imported.size() == 1 && theme.errors.size() == 2,
         "theme import accepts valid themes and rejects music and default ID");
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
    index << R"({"formatVersion":1,"packages":[]})";
  }
  resources().mount(builtin);
  AppState state;
  state.settings.language = Language::English;
  state.library = std::move(library);
  state.themes = std::move(themes);
  ContentFlow content;
  content.configure(musicDirectory, themeDirectory,
                    ResourceId{"packages/index.json"});

  // ContentFlow two-phase overwrite confirmation (cancel preserves existing,
  // confirm overwrites and reloads library).
  const auto waitImport = [&](ContentFlow &flow, AppState &s) {
    ContentUpdate u;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
      u = flow.pollImport(s);
      if (u.importFinished) {
        return u;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return u;
  };

  const auto pkgV3 = crafted / "external.one-v3.zip";
  makePkgZip(pkgV3, "external.one", "External One v3", 3);
  expect(content.startMusicImport(state, {pathToUtf8(pkgV3)}),
         "ContentFlow starts music import for overwrite prompt");
  const auto prompted = waitImport(content, state);
  expect(prompted.importFinished && prompted.overwriteConfirm.has_value() &&
             content.hasPendingOverwrite() &&
             prompted.overwriteConfirm->message.find("replay") !=
                 std::string::npos,
         "ContentFlow requests confirmation with replay invalidation warning");
  const auto cancelled = content.cancelOverwrite(state);
  expect(!content.hasPendingOverwrite() && !cancelled.notice &&
             std::ranges::find(state.library.packages, "external.one",
                               &MusicPackage::id)
                     ->version == 2,
         "cancelling overwrite leaves the existing package untouched");

  expect(content.startMusicImport(state, {pathToUtf8(pkgV3)}),
         "ContentFlow starts music import again for confirmed overwrite");
  const auto promptedAgain = waitImport(content, state);
  expect(promptedAgain.overwriteConfirm.has_value(),
         "second import prompts for overwrite confirmation");
  const auto startedOverwrite = content.confirmOverwrite(state);
  expect(startedOverwrite.importStarted && !content.hasPendingOverwrite(),
         "confirmOverwrite launches background overwrite pass");
  const auto overwritten = waitImport(content, state);
  const auto updatedPkg = std::ranges::find(state.library.packages,
                                            "external.one", &MusicPackage::id);
  expect(overwritten.importFinished && overwritten.musicChanged &&
             overwritten.musicReset && overwritten.notice.has_value() &&
             updatedPkg != state.library.packages.end() &&
             updatedPkg->version == 3 && updatedPkg->name == "External One v3",
         "confirmed overwrite replaces files and reloads the library");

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
