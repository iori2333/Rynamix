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

struct NoteStyle {
  float tailPivot = .7f;
  float patternLength = 180;
  float patternOpacity = .5f;
  float chordLength = 180;
  std::array<float, 3> holdingTint{1, 1.6f, 1};
};

struct HudColors {
  Color score = Color::white(), combo = Color::white();
  Color title{239, 247, 251}, subtitle{163, 188, 201}, icon{239, 247, 251};
  Color topGradient{0, 0, 0, 144}, healthGradient{210, 24, 38, 96};
  Color pauseOverlay{0, 0, 0, 145};
};

struct GameplayTheme {
  std::string id, name;

  using Slots = std::map<std::string, ResourceId, std::less<>>;
  std::shared_ptr<const Slots> defaults;
  Slots overrides;
  NoteStyle notes;
  HudColors hudColors;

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
    return buildGroup(key, parts, [&](const auto &images) {
      std::array<Texture, N> result;
      for (std::size_t i = 0; i < N; ++i)
        result[i] = renderer.createTexture(*images[i]);
      return result;
    });
  }

  // Include composition and upload in the same all-or-nothing fallback.
  template <std::size_t N, class Build>
  auto buildGroup(std::string_view key,
                  const std::array<std::string_view, N> &parts,
                  Build build) const {
    std::array<ImageSurface, N> images;
    try {
      if (readGroup(overrides, key, parts, images))
        return build(images);
    } catch (const std::exception &error) {
      report(key, error);
    }
    if (!readGroup(*defaults, key, parts, images))
      throw std::invalid_argument("incomplete default theme group: " +
                                  std::string(key));
    return build(images);
  }

private:
  void report(std::string_view key, const std::exception &error) const;
  static bool readGroup(const Slots &slots, std::string_view key,
                        std::span<const std::string_view> parts,
                        std::span<ImageSurface> result);
};

struct ThemeCatalog {
  // The first entry always represents the built-in HUD.
  std::vector<GameplayTheme> entries;
  const GameplayTheme &selected(std::string_view id) const;
};
ThemeCatalog loadThemes(const std::filesystem::path &directory);
} // namespace dnx
