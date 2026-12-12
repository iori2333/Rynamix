#pragma once

#include "dnx/render.h"
#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <nlohmann/json.hpp>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dnx {
inline constexpr char defaultThemeId[] = "default";

// Resolved as a unit inside GameplayTheme::load, before committing an override.
struct AnimationAssets {
  nlohmann::json definition;
  std::map<std::string, std::shared_ptr<Texture>> textures;
  ResourceId vertices;
};

class AnimationLoader {
public:
  explicit AnimationLoader(Renderer &renderer) : renderer_(renderer) {}
  AnimationAssets load(const ResourceId &file);

private:
  Renderer &renderer_;
  std::map<ResourceId, std::shared_ptr<Texture>> textures_;
};

struct GameplayTheme {
  std::string id, name;

  using Slots = std::map<std::string, ResourceId, std::less<>>;
  std::shared_ptr<const Slots> defaults;
  Slots overrides;

  const ResourceId &file(std::string_view key) const;
  template <class Loader> auto load(std::string_view key, Loader loader) const {
    if (const auto it = overrides.find(key); it != overrides.end()) {
      try {
        return loader(it->second);
      } catch (const std::exception &error) {
        report(key, error);
      }
    }
    return loader(defaults->at(std::string(key)));
  }
  Texture image(Renderer &renderer, std::string_view key) const;
  template <std::size_t N>
  std::array<Texture, N>
  group(Renderer &renderer, std::string_view key,
        const std::array<std::string_view, N> &parts) const {
    std::array<Texture, N> result;
    loadGroup(renderer, key, parts, result);
    return result;
  }

private:
  void report(std::string_view key, const std::exception &error) const;
  void loadGroup(Renderer &renderer, std::string_view key,
                 std::span<const std::string_view> parts,
                 std::span<Texture> result) const;
};

struct ThemeCatalog {
  // The first entry always represents the built-in HUD.
  std::vector<GameplayTheme> entries;
  const GameplayTheme &selected(std::string_view id) const;
};
ThemeCatalog loadThemes(const std::filesystem::path &directory);
} // namespace dnx
