#pragma once

#include <atomic>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ios>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dnx {
// A UTF-8 path in the resource namespace, independent of its mounted source.
class ResourceId {
public:
  ResourceId() = default;
  explicit ResourceId(std::string_view path) : path_(path) {}
  static ResourceId fromUri(std::string_view uri);
  ResourceId operator/(std::string_view part) const;
  ResourceId parent() const;
  const std::string &path() const { return path_; }
  std::string uri() const { return "res://" + path_; }
  bool empty() const { return path_.empty(); }
  void clear() { path_.clear(); }
  bool operator==(const ResourceId &) const = default;

  std::strong_ordering operator<=>(const ResourceId &other) const {
    return path_.compare(other.path_) <=> 0;
  }

private:
  std::string path_;
};

class ResourceStream {
public:
  ~ResourceStream();
  ResourceStream(ResourceStream &&) noexcept;
  ResourceStream &operator=(ResourceStream &&) noexcept;
  std::size_t size() const;
  std::size_t tell() const;
  void seek(std::int64_t offset,
            std::ios_base::seekdir origin = std::ios_base::beg);
  // Short reads indicate EOF. IO errors throw.
  std::size_t read(std::span<std::byte> buffer);

private:
  friend class Vfs;
  explicit ResourceStream(const ResourceId &id);
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

using ResourceBytes = std::vector<std::uint8_t>;

class Vfs {
public:
  ~Vfs();
  Vfs(const Vfs &) = delete;
  Vfs &operator=(const Vfs &) = delete;
  void useSource(const std::filesystem::path &source);
  void mount(const std::filesystem::path &source, const ResourceId &point = {});
  void unmount(const std::filesystem::path &source);
  // Supports archives inside Android APK assets without unpacking them.
  void mountArchive(std::string_view source, const ResourceId &point = {});
  ResourceStream open(const ResourceId &id);
  bool exists(const ResourceId &id);
  ResourceBytes
  read(const ResourceId &id,
       std::size_t limit = std::numeric_limits<std::size_t>::max());
  // Copies every file in a mounted ZIP archive to disk. Archive member paths
  // must be safe relative paths; directories are created as needed.
  void extractArchive(std::string_view source,
                      const std::filesystem::path &directory);

private:
  friend Vfs &resources();
  Vfs();
  void ensureMounted();
  std::atomic<bool> mounted_{false};
};

Vfs &resources();
inline const ResourceId gameAssets;
} // namespace dnx
