#include "dnx/resources.h"
#include "dnx/pathutil.h"
#include <array>
#include <print>
#include <stdexcept>

namespace {
void expect(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
void checkStreams(const dnx::ResourceId &id) {
  auto first = dnx::resources().open(id);
  auto second = dnx::resources().open(id);
  expect(SDL_GetIOSize(first.get()) == 256, "stream reports its entry size");
  expect(SDL_SeekIO(first.get(), -3, SDL_IO_SEEK_END) == 253,
         "stream seeks from the entry end");
  std::array<std::uint8_t, 3> bytes{};
  expect(SDL_ReadIO(first.get(), bytes.data(), bytes.size()) == bytes.size() &&
             bytes == std::array<std::uint8_t, 3>{253, 254, 255},
         "stream reads the tail after seeking");
  expect(SDL_SeekIO(first.get(), -256, SDL_IO_SEEK_CUR) == 0,
         "stream rewinds relative to its current position");
  expect(SDL_SeekIO(second.get(), 100, SDL_IO_SEEK_SET) == 100 &&
             SDL_TellIO(first.get()) == 0,
         "independent handles preserve independent positions");
  expect(SDL_ReadIO(second.get(), bytes.data(), bytes.size()) == bytes.size() &&
             bytes == std::array<std::uint8_t, 3>{100, 101, 102},
         "a second handle reads the selected range");
}
} // namespace
int main() try {
  using namespace dnx;
  const auto id = ResourceId::fromUri("res://unicode/素材.bin");
  expect(id == ResourceId("unicode") / "素材.bin" &&
             id.uri() == "res://unicode/素材.bin" &&
             id.parent() == ResourceId("unicode"),
         "resource identity is independent of native paths");
  auto &vfs = resources();
  const std::filesystem::path fixtures(DNX_VFS_FIXTURES);
  vfs.useSource(fixtures / "loose");
  const auto loose = vfs.read(id);
  checkStreams(id);
  expect(vfs.read(ResourceId("empty.bin")).empty(), "empty resources load");
  vfs.useSource(fixtures / "resources.rpak");
  expect(vfs.read(id) == loose, "directory and compressed archive bytes match");
  checkStreams(id);
  bool absent = false;
  try {
    (void)vfs.read(ResourceId("data/hud/layout.json"));
  } catch (const std::runtime_error &) {
    absent = true;
  }
  expect(absent, "a package does not fall back to the development assets");
  vfs.useSource(fixtures / "loose");
  vfs.mountArchive(pathToUtf8(fixtures / "resources.rpak"));
  const auto overridden = vfs.read(ResourceId("shared.txt"));
  expect(std::string(overridden.begin(), overridden.end()) == "packed",
         "SDL-backed archives take mount priority over loose files");
  checkStreams(id);
  vfs.useSource(fixtures / "loose");
  vfs.mountArchive(pathToUtf8(fixtures / "resources.rpak"),
                   ResourceId("addon"));
  expect(vfs.read(ResourceId("addon") / id.path()) == loose,
         "archives mount at a logical namespace prefix");
  std::println("resource IDs, directory/archive parity, SDL archive IO and "
               "seek checks passed");
} catch (const std::exception &error) {
  std::println(stderr, "resource checks failed: {}", error.what());
  return 1;
}
