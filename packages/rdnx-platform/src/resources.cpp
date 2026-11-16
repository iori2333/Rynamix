#include "dnx/resources.h"
#include "dnx/pathutil.h"
#include "platform_internal.h"
#include <physfs.h>
#include <stdexcept>

namespace dnx {
namespace {
void requirePhysics(bool success) {
  if (!success) {
    throw std::runtime_error(PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
  }
}
Sint64 SDLCALL streamSize(void *data) {
  return PHYSFS_fileLength(static_cast<PHYSFS_File *>(data));
}
Sint64 SDLCALL streamSeek(void *data, Sint64 offset, SDL_IOWhence whence) {
  auto *file = static_cast<PHYSFS_File *>(data);
  const auto base = whence == SDL_IO_SEEK_SET   ? 0
                    : whence == SDL_IO_SEEK_CUR ? PHYSFS_tell(file)
                                                : PHYSFS_fileLength(file);
  if (!PHYSFS_seek(file, base + offset)) {
    SDL_SetError("%s", PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
    return -1;
  }
  return PHYSFS_tell(file);
}
std::size_t SDLCALL streamRead(void *data, void *buffer, std::size_t size,
                               SDL_IOStatus *status) {
  auto *file = static_cast<PHYSFS_File *>(data);
  const auto count = PHYSFS_readBytes(file, buffer, size);
  if (count < 0) {
    SDL_SetError("%s", PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
    *status = SDL_IO_STATUS_ERROR;
    return 0;
  }
  if (static_cast<std::size_t>(count) < size) {
    *status = SDL_IO_STATUS_EOF;
  }
  return static_cast<std::size_t>(count);
}
bool SDLCALL streamClose(void *data) {
  return PHYSFS_close(static_cast<PHYSFS_File *>(data)) != 0;
}
struct ArchiveStream {
  ResourceStream stream;
  std::string source;
  PHYSFS_Io io{};
};
PHYSFS_Io *openArchive(const std::string &source);
ArchiveStream &archive(PHYSFS_Io *io) {
  return *static_cast<ArchiveStream *>(io->opaque);
}
PHYSFS_Io *openArchive(const std::string &source) {
  ResourceStream stream(SDL_IOFromFile(source.c_str(), "rb"));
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
ResourceStream Vfs::open(const ResourceId &id) {
  ensureMounted();
  auto *file = PHYSFS_openRead(id.path().c_str());
  if (!file) {
    throw std::runtime_error(id.uri() + ": " +
                             PHYSFS_getErrorByCode(PHYSFS_getLastErrorCode()));
  }
  SDL_IOStreamInterface interface{};
  SDL_INIT_INTERFACE(&interface);
  interface.size = streamSize;
  interface.seek = streamSeek;
  interface.read = streamRead;
  interface.close = streamClose;
  ResourceStream stream(SDL_OpenIO(&interface, file));
  if (!stream) {
    PHYSFS_close(file);
    throw std::runtime_error(SDL_GetError());
  }
  return stream;
}
ResourceBytes Vfs::read(const ResourceId &id) {
  auto stream = open(id);
  ResourceBytes bytes(static_cast<std::size_t>(SDL_GetIOSize(stream.get())));
  if (SDL_ReadIO(stream.get(), bytes.data(), bytes.size()) != bytes.size()) {
    throw std::runtime_error(id.uri() + ": " + SDL_GetError());
  }
  return bytes;
}
} // namespace dnx
