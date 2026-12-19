#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <utility>

#include <SDL3/SDL_iostream.h>
#include <physfs.h>

#include <dnx/pathutil.h>
#include <dnx/resources.h>
#include "platform_internal.h"

namespace dnx {
namespace {
void requirePhysics(bool success) {
  if (!success) {
    throw std::runtime_error(PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
  }
}

struct CloseArchive {
  void operator()(SDL_IOStream *stream) const { SDL_CloseIO(stream); }
};

using ArchiveInput = std::unique_ptr<SDL_IOStream, CloseArchive>;

struct ArchiveStream {
  ArchiveInput stream;
  std::string source;
  PHYSFS_Io io{};
};

PHYSFS_Io *openArchive(const std::string &source);

ArchiveStream &archive(PHYSFS_Io *io) {
  return *static_cast<ArchiveStream *>(io->opaque);
}

PHYSFS_Io *openArchive(const std::string &source) {
  ArchiveInput stream(SDL_IOFromFile(source.c_str(), "rb"));

  if (!stream) {
    PHYSFS_setErrorCode(PHYSFS_ERR_IO);
    return nullptr;
  }

  auto state = std::make_unique<ArchiveStream>();
  state->stream = std::move(stream);
  state->source = source;
  auto &io = state->io;
  io.opaque = state.get();
  io.read = [](PHYSFS_Io *self, void *buffer,
               PHYSFS_uint64 size) -> PHYSFS_sint64 {
    auto *input = archive(self).stream.get();
    const auto count =
        SDL_ReadIO(input, buffer, static_cast<std::size_t>(size));
    if (SDL_GetIOStatus(input) == SDL_IO_STATUS_ERROR) {
      PHYSFS_setErrorCode(PHYSFS_ERR_IO);
      return -1;
    }
    return count;
  };
  io.seek = [](PHYSFS_Io *self, PHYSFS_uint64 position) {
    if (SDL_SeekIO(archive(self).stream.get(), position, SDL_IO_SEEK_SET) < 0) {
      PHYSFS_setErrorCode(PHYSFS_ERR_IO);
      return 0;
    }
    return 1;
  };
  io.tell = [](PHYSFS_Io *self) -> PHYSFS_sint64 {
    return SDL_TellIO(archive(self).stream.get());
  };
  io.length = [](PHYSFS_Io *self) -> PHYSFS_sint64 {
    return SDL_GetIOSize(archive(self).stream.get());
  };
  io.duplicate = [](PHYSFS_Io *self) -> PHYSFS_Io * {
    auto *copy = openArchive(archive(self).source);
    if (copy && !copy->seek(copy, self->tell(self))) {
      copy->destroy(copy);
      return nullptr;
    }
    return copy;
  };
  io.flush = [](PHYSFS_Io *) { return 1; };
  io.destroy = [](PHYSFS_Io *self) { delete &archive(self); };
  return &state.release()->io;
}
} // namespace
ResourceId ResourceId::fromUri(std::string_view uri) {
  if (!uri.starts_with("res://")) {
    throw std::invalid_argument("Resource URI must use res://");
  }
  return ResourceId(uri.substr(6));
}

ResourceId ResourceId::operator/(std::string_view part) const {
  return ResourceId(path_.empty() ? std::string(part)
                                  : path_ + '/' + std::string(part));
}

ResourceId ResourceId::parent() const {
  const auto slash = path_.find_last_of('/');
  return slash == std::string::npos ? ResourceId{}
                                    : ResourceId(path_.substr(0, slash));
}

Vfs::Vfs() { requirePhysics(platform::initializeVfs()); }
Vfs::~Vfs() { PHYSFS_deinit(); }

Vfs &resources() {
  static Vfs instance;
  return instance;
}

void Vfs::ensureMounted() {
  if (!mounted_) {
    platform::mountDefaultResources(*this);
  }
}

void Vfs::mount(const std::filesystem::path &source, const ResourceId &point) {
  requirePhysics(
      PHYSFS_mount(pathToUtf8(source).c_str(), point.path().c_str(), 0));
  mounted_ = true;
}

void Vfs::unmount(const std::filesystem::path &source) {
  requirePhysics(PHYSFS_unmount(pathToUtf8(source).c_str()));
  const std::unique_ptr<char *, decltype(&PHYSFS_freeList)> paths(
      PHYSFS_getSearchPath(), PHYSFS_freeList);
  mounted_ = paths && *paths;
}

void Vfs::mountArchive(std::string_view source, const ResourceId &point) {
  const std::string name(source);
  auto *io = openArchive(name);
  requirePhysics(io != nullptr);
  if (!PHYSFS_mountIo(io, name.c_str(), point.path().c_str(), 0)) {
    const std::string error = PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode());
    io->destroy(io);
    throw std::runtime_error(error);
  }
  mounted_ = true;
}

void Vfs::useSource(const std::filesystem::path &source) {
  const std::unique_ptr<char *, decltype(&PHYSFS_freeList)> paths(
      PHYSFS_getSearchPath(), PHYSFS_freeList);
  for (auto **path = paths.get(); *path; ++path) {
    requirePhysics(PHYSFS_unmount(*path));
  }
  mount(source);
}

bool Vfs::exists(const ResourceId &id) {
  ensureMounted();
  return PHYSFS_exists(id.path().c_str()) != 0;
}

struct ResourceStream::Impl {
  explicit Impl(const ResourceId &id)
      : file(PHYSFS_openRead(id.path().c_str()), PHYSFS_close) {
    if (!file) {
      throw std::runtime_error(
          id.uri() + ": " + PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
    }
    const auto length = PHYSFS_fileLength(file.get());
    requirePhysics(length >= 0);
    if (!std::in_range<std::size_t>(length)) {
      throw std::length_error(id.uri() + ": resource too large");
    }
    size = static_cast<std::size_t>(length);
  }

  std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> file;
  std::size_t size;
};

ResourceStream::ResourceStream(const ResourceId &id)
    : impl_(std::make_unique<Impl>(id)) {}

ResourceStream::~ResourceStream() = default;
ResourceStream::ResourceStream(ResourceStream &&) noexcept = default;
ResourceStream &ResourceStream::operator=(ResourceStream &&) noexcept = default;

std::size_t ResourceStream::size() const { return impl_->size; }

std::size_t ResourceStream::tell() const {
  const auto position = PHYSFS_tell(impl_->file.get());
  requirePhysics(position >= 0);
  return static_cast<std::size_t>(position);
}

void ResourceStream::seek(std::int64_t offset, std::ios_base::seekdir origin) {
  const auto base =
      static_cast<std::int64_t>(origin == std::ios_base::end   ? size()
                                : origin == std::ios_base::cur ? tell()
                                                               : 0);
  if (offset < -base || offset > static_cast<std::int64_t>(size()) - base) {
    throw std::out_of_range("Resource seek outside entry");
  }
  requirePhysics(PHYSFS_seek(impl_->file.get(), base + offset));
}

std::size_t ResourceStream::read(std::span<std::byte> buffer) {
  if (buffer.empty()) {
    return 0;
  }
  const auto count =
      PHYSFS_readBytes(impl_->file.get(), buffer.data(), buffer.size());
  requirePhysics(count >= 0);
  if (static_cast<std::size_t>(count) < buffer.size() && tell() != size()) {
    throw std::runtime_error("Truncated resource");
  }
  return static_cast<std::size_t>(count);
}

ResourceStream Vfs::open(const ResourceId &id) {
  ensureMounted();
  return ResourceStream(id);
}

ResourceBytes Vfs::read(const ResourceId &id, std::size_t limit) {
  auto stream = open(id);
  if (stream.size() > limit) {
    throw std::length_error(id.uri() + ": resource exceeds size limit");
  }
  ResourceBytes bytes(stream.size());
  stream.read(std::as_writable_bytes(std::span(bytes)));
  return bytes;
}

void Vfs::extractArchive(std::string_view source,
                         const std::filesystem::path &directory) {
  ensureMounted();
  static std::atomic<std::uint64_t> counter{};
  const std::string mountPoint =
      "__rdnx_extract_" + std::to_string(counter.fetch_add(1));
  const std::string archiveName = mountPoint + ".zip";
  const std::string name(source);
  auto *io = openArchive(name);
  if (!io) {
    throw std::runtime_error(PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
  }
  if (!PHYSFS_mountIo(io, archiveName.c_str(), mountPoint.c_str(), 0)) {
    const std::string error = PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode());
    io->destroy(io);
    throw std::runtime_error(error);
  }
  mounted_ = true;
  struct Unmount {
    const std::string &name;
    ~Unmount() { PHYSFS_unmount(name.c_str()); }
  } unmount{archiveName};

  constexpr int maxDepth = 32;
  constexpr std::size_t maxEntries = 10000;
  constexpr std::uint64_t maxTotalBytes = 2ULL * 1024 * 1024 * 1024;
  std::size_t entryCount = 0;
  std::uint64_t totalBytes = 0;

  const auto extract = [&](auto &&self, const std::string &virtualDirectory,
                           const std::filesystem::path &relative,
                           int depth) -> void {
    if (depth > maxDepth) {
      throw std::invalid_argument("Archive directory nesting exceeds limit");
    }
    std::unique_ptr<char *, decltype(&PHYSFS_freeList)> entries(
        PHYSFS_enumerateFiles(virtualDirectory.c_str()), PHYSFS_freeList);
    if (!entries) {
      throw std::runtime_error(
          PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
    }
    for (char **entry = entries.get(); *entry; ++entry) {
      if (++entryCount > maxEntries) {
        throw std::invalid_argument("Archive contains too many entries");
      }
      const std::string member(*entry);
      const bool hasControlChar = std::ranges::any_of(
          member, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
      if (member.empty() || member == "." || member == ".." || hasControlChar ||
          member.find_first_of("/\\:") != std::string::npos ||
          member.find('\0') != std::string::npos) {
        throw std::invalid_argument("Unsafe archive entry: " + member);
      }
      const std::string virtualPath = virtualDirectory + "/" + member;
      const auto relativePath = relative / pathFromUtf8(member);
      const auto outputPath = directory / relativePath;
      PHYSFS_Stat stat{};
      if (!PHYSFS_stat(virtualPath.c_str(), &stat)) {
        throw std::runtime_error(
            PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
      }
      if (stat.filetype == PHYSFS_FILETYPE_DIRECTORY) {
        std::filesystem::create_directories(outputPath);
        self(self, virtualPath, relativePath, depth + 1);
        continue;
      }
      if (stat.filetype != PHYSFS_FILETYPE_REGULAR) {
        throw std::invalid_argument("Unsupported archive entry: " + member);
      }
      if (outputPath.has_parent_path()) {
        std::filesystem::create_directories(outputPath.parent_path());
      }
      std::unique_ptr<PHYSFS_File, decltype(&PHYSFS_close)> input(
          PHYSFS_openRead(virtualPath.c_str()), PHYSFS_close);
      if (!input) {
        throw std::runtime_error(
            PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
      }
      std::ofstream output(outputPath, std::ios::binary | std::ios::trunc);
      if (!output) {
        throw std::runtime_error("Cannot create extracted file: " +
                                 pathToUtf8(outputPath));
      }
      std::array<char, 64 * 1024> buffer{};
      for (;;) {
        const auto count =
            PHYSFS_readBytes(input.get(), buffer.data(), buffer.size());
        if (count < 0) {
          throw std::runtime_error(
              PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
        }
        if (count == 0) {
          break;
        }
        if (static_cast<std::uint64_t>(count) > maxTotalBytes - totalBytes) {
          throw std::invalid_argument(
              "Archive uncompressed size exceeds limit");
        }
        totalBytes += static_cast<std::uint64_t>(count);
        output.write(buffer.data(), count);
        if (!output) {
          throw std::runtime_error("Cannot write extracted file: " +
                                   pathToUtf8(outputPath));
        }
      }
    }
  };
  extract(extract, mountPoint, {}, 0);
}
} // namespace dnx
