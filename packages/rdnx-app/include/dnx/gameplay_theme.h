#pragma once

#include "dnx/render.h"
#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dnx {
inline constexpr char defaultThemeId[] = "default";

struct GameplayTheme {
  std::string id, name;

  using Files = std::vector<ResourceId>;
  using Slots = std::map<std::string, Files, std::less<>>;
  std::shared_ptr<const Slots> defaults;
  Slots overrides;

  const ResourceId &file(std::string_view key) const;
  template <class Loader> auto load(std::string_view key, Loader loader) const {
    return withFiles(key,
                     [&](const Files &files) { return loader(files.at(0)); });
  }
  Texture image(Renderer &renderer, std::string_view key) const;
  template <std::size_t N>
  std::array<Texture, N> group(Renderer &renderer, std::string_view key) const {
    std::array<Texture, N> result;
    loadGroup(renderer, key, result);
    return result;
  }

private:
  void report(std::string_view key, const std::exception &error) const;
  template <class Loader>
  auto withFiles(std::string_view key, Loader loader) const {
    if (const auto it = overrides.find(key); it != overrides.end()) {
      try {
        return loader(it->second);
      } catch (const std::exception &error) {
        report(key, error);
      }
    }
    return loader(defaults->at(std::string(key)));
  }
  void loadGroup(Renderer &renderer, std::string_view key,
                 std::span<Texture> result) const;
};

struct ThemeCatalog {
  // The first entry always represents the built-in HUD.
  std::vector<GameplayTheme> entries;
  const GameplayTheme &selected(std::string_view id) const;
};
ThemeCatalog loadThemes(const std::filesystem::path &directory);
} // namespace dnx
