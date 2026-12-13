#include <array>
#include <print>
#include <stdexcept>

#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/resources.h>
#include <dnx/tests/test.h>

namespace {
void checkStreams(const dnx::ResourceId &id) {
  auto first = dnx::resources().open(id);
  auto second = dnx::resources().open(id);
  expect(first.size() == 256, "stream reports its entry size");
  first.seek(-3, std::ios_base::end);
  expect(first.tell() == 253, "stream seeks from the entry end");
  std::array<std::uint8_t, 3> bytes{};
  expect(first.read(std::as_writable_bytes(std::span(bytes))) == bytes.size() &&
             bytes == std::array<std::uint8_t, 3>{253, 254, 255},
         "stream reads the tail after seeking");
  expect(first.read(std::as_writable_bytes(std::span(bytes))) == 0,
         "read at EOF");
  first.seek(-256, std::ios_base::cur);
  expect(first.tell() == 0, "stream rewinds relative to its current position");
  bool invalidSeek = false;

  try {
    first.seek(-1);
  } catch (const std::out_of_range &) {
    invalidSeek = true;
  }

  expect(invalidSeek && first.tell() == 0,
         "out-of-range seeks leave position unchanged");
  second.seek(100);
  expect(second.tell() == 100 && first.tell() == 0,
         "independent handles preserve independent positions");
  expect(second.read(std::as_writable_bytes(std::span(bytes))) ==
                 bytes.size() &&
             bytes == std::array<std::uint8_t, 3>{100, 101, 102},
         "a second handle reads the selected range");
}
} // namespace
int testMain() {
  dnx::platform::initialize();
  using namespace dnx;
  const auto id = ResourceId::fromUri("res://unicode/素材.bin");
  expect(id == ResourceId("unicode") / "素材.bin" &&
             id.uri() == "res://unicode/素材.bin" &&
             id.parent() == ResourceId("unicode"),
         "resource identity is independent of native paths");
  auto &vfs = resources();
  const std::filesystem::path fixtures(DNX_VFS_FIXTURES);
  vfs.useSource(fixtures / "loose");
  const auto loose = vfs.read(id, 256);
  bool oversized = false;

  try {
    (void)vfs.read(id, 255);
  } catch (const std::length_error &) {
    oversized = true;
  }

  expect(oversized, "size limit checked before allocation");
  checkStreams(id);
  expect(vfs.read(ResourceId("empty.bin")).empty(), "empty resources load");
  const ResourceId looseOnly("loose-only.txt");
  expect(vfs.exists(looseOnly), "the loose source contains its marker");
  vfs.useSource(fixtures / "resources.rpak");
  expect(vfs.read(id) == loose, "directory and compressed archive bytes match");
  checkStreams(id);
  bool absent = false;

  try {
    (void)vfs.read(looseOnly);
  } catch (const std::runtime_error &) {
    absent = true;
  }

  expect(absent, "replacing the source removes the previous mount");
  vfs.useSource(fixtures / "loose");
  vfs.mountArchive(pathToUtf8(fixtures / "resources.rpak"));
  const auto overridden = vfs.read(ResourceId("shared.txt"));
  expect(std::string(overridden.begin(), overridden.end()) == "packed",
         "SDL-backed archives take mount priority over loose files");
  vfs.useSource(fixtures / "loose");
  vfs.mountArchive(pathToUtf8(fixtures / "resources.rpak"),
                   ResourceId("addon"));
  expect(vfs.read(ResourceId("addon") / id.path()) == loose,
         "archives mount at a logical namespace prefix");
  std::println("resource IDs, directory/archive parity, SDL archive IO and "
               "seek checks passed");
  return 0;
}
