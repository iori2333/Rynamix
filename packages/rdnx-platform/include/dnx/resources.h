#pragma once
#include <SDL3/SDL.h>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <memory>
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
struct CloseResourceStream {
  void operator()(SDL_IOStream *stream) const { SDL_CloseIO(stream); }
};
using ResourceStream = std::unique_ptr<SDL_IOStream, CloseResourceStream>;
using ResourceBytes = std::vector<std::uint8_t>;

class Vfs {
public:
  ~Vfs();
  Vfs(const Vfs &) = delete;
  Vfs &operator=(const Vfs &) = delete;
  void useSource(const std::filesystem::path &source);
  void mount(const std::filesystem::path &source, const ResourceId &point = {});
  // Supports archives inside Android APK assets without unpacking them.
  void mountArchive(std::string_view source, const ResourceId &point = {});
  ResourceStream open(const ResourceId &id);
  bool exists(const ResourceId &id);
  ResourceBytes read(const ResourceId &id);

private:
  friend Vfs &resources();
  Vfs();
  void ensureMounted();
  bool mounted_ = false;
};
Vfs &resources();
inline const ResourceId gameAssets;
} // namespace dnx
