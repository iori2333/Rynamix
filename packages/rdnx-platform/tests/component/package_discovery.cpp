#include <fstream>

#include <dnx/platform.h>
#include <dnx/tests/fixtures.h>

int testMain() {
  namespace fs = std::filesystem;
  using namespace dnx::platform;
  test::TempDirectory fixture;
  const auto root = fixture.path / "packages";
  expect(discoverMusicPackages(root).empty() && fs::is_directory(root),
         "discovery creates an empty directory");

  const auto file = [&](const fs::path &name) {
    const auto path = root / name;
    fs::create_directories(path.parent_path());
    expect(bool(std::ofstream(path) << "{}"), "create a discovery marker");
  };

  // Discovery uses names only. Archive decoding belongs to the VFS tests.
  file("shared.zip");
  file("shared/package.json");
  file("literal.zip/song.json");
  file("song/song.json");
  file("theme/theme.json");
  file("theme.zip");
  file("zipped.ZIP");
  file("unrelated.txt");
  file("empty/other.json");

  expect(discoverMusicPackages(root) ==
             std::vector<fs::path>{root / "literal.zip", root / "shared",
                                   root / "song", root / "zipped.ZIP"},
         "music checks both manifests, prefers directories and orders results "
         "by ID");

  expect(packageId(root / "literal.zip") == "literal.zip" &&
             packageId(root / "zipped.ZIP") == "zipped",
         "only archive files drop the extension");

  expect(discoverThemes(root) ==
             std::vector<fs::path>{root / "theme", root / "zipped.ZIP"},
         "themes require theme.json and prefer the matching directory");
  return 0;
}
