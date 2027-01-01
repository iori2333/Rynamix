#pragma once

#include <array>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <dnx/animation_asset.h>
#include <dnx/game/playfield_visuals.h>
#include <dnx/render.h>
#include <dnx/resources.h>

namespace dnx {
inline constexpr char defaultThemeId[] = "default";

// Resolved as a unit inside Theme::load, before committing an override.
struct AnimationAssets {
  nlohmann::json definition;
  std::map<std::string, std::shared_ptr<Texture>> textures;
  ResourceId vertices;
};

struct Theme;

// Only CPU data travels through the worker pool. Device resources are
// created and retained by the loader on the rendering thread.
class ThemeBatch {
public:
  static ThemeBatch gameplay(const Theme &theme);

private:
  friend class ThemeLoader;
  void prepareAnimation(const ResourceId &file);
  void prepareImage(const ResourceId &file);
  render::Image takeImage(const ResourceId &file);
  std::uint64_t pixels_ = 0;

  struct Source {
    nlohmann::json definition;
    std::map<std::string, ResourceId> textures;
    ResourceId vertices;
  };

  std::map<ResourceId, Source> sources_;
  std::map<ResourceId, render::Image> images_;
};

struct HudColors {
  Color score = Color::white(), combo = Color::white();
  Color title{239, 247, 251}, subtitle{163, 188, 201}, icon{239, 247, 251};
  Color topGradient{0, 0, 0, 144}, healthGradient{210, 24, 38, 96};
  Color apGlow{255, 221, 153}, fcGlow{143, 237, 172}, missGlow{180, 92, 117};
  Color pauseOverlay{0, 0, 0, 145};
};

struct NoteStyleOverrides {
  std::optional<float> tailPivot;
  std::optional<float> patternLength;
  std::optional<float> patternOpacity;
  std::optional<float> chordLength;
};

struct HudColorOverrides {
  std::optional<Color> score, combo, title, subtitle, icon, topGradient,
      healthGradient, apGlow, fcGlow, missGlow, pauseOverlay;
};

struct Theme {
  std::string id, name, author;
  int version = 0;

  using Slots = std::map<std::string, ResourceId, std::less<>>;
  struct Layer {
    std::string id;
    Slots overrides;
    bool startupAnimationDisabled = false;
  };
  struct Declared {
    NoteStyleOverrides notes;
    HudColorOverrides hudColors;
    bool hasStartupSection = false;
    std::optional<Color> startupBackground;
  };

  std::shared_ptr<const Slots> defaults;
  Slots overrides;
  std::vector<Layer> layers;
  Declared declared;
  game::NoteStyle notes;
  HudColors hudColors;
  Color startupBackground = Color::white();
  bool startupAnimationDisabled = false;

  const ResourceId &file(std::string_view key) const;
  std::optional<ResourceId> startupAnimation() const;

  template <class Loader> auto load(std::string_view key, Loader loader) const {
    if (!layers.empty()) {
      for (const auto &layer : layers) {
        if (const auto it = layer.overrides.find(key);
            it != layer.overrides.end()) {
          try {
            return loader(it->second);
          } catch (const std::exception &error) {
            report(key, error);
          }
        }
      }
    } else if (const auto it = overrides.find(key); it != overrides.end()) {
      try {
        return loader(it->second);
      } catch (const std::exception &error) {
        report(key, error);
      }
    }
    return loader(defaults->at(std::string(key)));
  }

private:
  friend class ThemeLoader;
  void report(std::string_view key, const std::exception &error) const;
};

class ThemeLoader {
public:
  ThemeLoader(render::Device &device, const Theme &theme, ThemeBatch batch = {})
      : device_(device), theme_(theme), batch_(std::move(batch)) {}

  ThemeLoader(Renderer &renderer, const Theme &theme, ThemeBatch batch = {})
      : ThemeLoader(renderer.device(), theme, std::move(batch)) {}

  render::Device &device() const { return device_; }
  const Theme &theme() const { return theme_; }
  AnimationAssets animation(const ResourceId &file);
  AnimationAsset
  readAnimation(const AnimationAssets &assets,
                std::initializer_list<std::string_view> variants = {});
  AnimationAsset
  loadAnimation(const ResourceId &file,
                std::initializer_list<std::string_view> variants = {});
  AnimationAsset
  loadAnimation(std::string_view key,
                std::initializer_list<std::string_view> variants = {});
  Texture image(std::string_view key);

  template <std::size_t N>
  std::array<Texture, N> group(std::string_view key,
                               const std::array<std::string_view, N> &parts) {
    return buildGroup(key, parts, [&](const auto &images) {
      std::array<Texture, N> result;
      for (std::size_t i = 0; i < N; ++i) {
        result[i] = device_.upload(images[i]);
      }
      return result;
    });
  }

  // Include composition and upload in the same all-or-nothing fallback.
  template <std::size_t N, class Build>
  auto buildGroup(std::string_view key,
                  const std::array<std::string_view, N> &parts, Build build) {
    if (!theme_.layers.empty()) {
      for (const auto &layer : theme_.layers) {
        try {
          std::array<render::Image, N> images;
          if (readGroup(layer.overrides, key, parts, images)) {
            return build(images);
          }
        } catch (const std::exception &error) {
          theme_.report(key, error);
        }
      }
    } else {
      try {
        std::array<render::Image, N> images;
        if (readGroup(theme_.overrides, key, parts, images)) {
          return build(images);
        }
      } catch (const std::exception &error) {
        theme_.report(key, error);
      }
    }
    std::array<render::Image, N> images;
    if (!readGroup(*theme_.defaults, key, parts, images)) {
      throw std::invalid_argument("incomplete default theme group: " +
                                  std::string(key));
    }
    return build(images);
  }

private:
  render::Device &device_;
  const Theme &theme_;
  ThemeBatch batch_;
  std::map<ResourceId, std::shared_ptr<Texture>> textures_;
  AnimationAsset::Cache animationCache_;
  bool readGroup(const Theme::Slots &slots, std::string_view key,
                 std::span<const std::string_view> parts,
                 std::span<render::Image> result);
};

struct ThemeCatalog {
  // The first entry always represents the built-in theme.
  std::vector<Theme> entries;
  const Theme &selected(std::string_view id) const;
  // Composes enabled external themes in descending priority order (top first)
  // over the built-in default theme at the bottom.
  Theme compose(std::span<const std::string> enabledIds) const;
};

ThemeCatalog loadThemes(const std::filesystem::path &directory);
// Loads and mounts one external theme directory or archive. Throws if its
// manifest or ID is invalid.
Theme loadExternalTheme(const std::filesystem::path &source, const Theme &base);
} // namespace dnx
