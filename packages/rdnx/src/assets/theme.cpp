#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <stdexcept>

#include <dnx/image_assets.h>
#include <dnx/json.h>
#include <dnx/pathutil.h>
#include <dnx/platform.h>
#include <dnx/print.h>
#include <dnx/theme.h>

namespace dnx {
const Theme &ThemeCatalog::selected(std::string_view id) const {
  const auto it = std::ranges::find(entries, id, &Theme::id);
  return it == entries.end() ? entries.at(0) : *it;
}

namespace {
ResourceId themeRoot(std::string_view id) { return ResourceId("themes") / id; }

bool isLayeredStrip(std::string_view key) {
  return key == "layout.piano" || key == "layout.side" ||
         key == "layout.progress";
}

bool knownResource(const Theme::Slots &defaults, const std::string &key) {
  if (defaults.contains(key) || key == "animations.startup") {
    return true;
  }
  // Optional glow parts follow the core's schema even in a core-only theme.
  constexpr std::string_view glow = ".glow.";
  const auto layer = key.find(glow);
  if (layer == std::string::npos ||
      !isLayeredStrip(std::string_view(key).substr(0, layer))) {
    return false;
  }
  return defaults.contains(key.substr(0, layer) + ".core." +
                           key.substr(layer + glow.size()));
}

bool readNoteStyle(game::NoteStyle &style, std::string_view key,
                   const nlohmann::json &value) {
  const auto number = [](const nlohmann::json &item, float min, float max) {
    if (!item.is_number()) {
      throw std::invalid_argument("expected a number");
    }
    const float v = item.get<float>();
    if (!std::isfinite(v) || v < min || v > max) {
      throw std::invalid_argument("theme style value out of range");
    }
    return v;
  };
  if (key == "notes.hold.tailPivot") {
    style.tailPivot = number(value, 0, 1);
  } else if (key == "notes.hold.patternLength") {
    style.patternLength = number(value, 1, 65536);
  } else if (key == "notes.hold.patternOpacity") {
    style.patternOpacity = number(value, 0, 1);
  } else if (key == "notes.hold.chordLength") {
    style.chordLength = number(value, 0, 65536);
  } else {
    return false;
  }
  return true;
}

Color hudColor(const nlohmann::json &value) {
  const auto &text = value.get_ref<const std::string &>();
  if (text.size() != 9 || text.front() != '#') {
    throw std::invalid_argument("expected #RRGGBBAA");
  }
  std::uint32_t rgba{};
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data() + 1, end, rgba, 16);
  if (result.ec != std::errc{} || result.ptr != end) {
    throw std::invalid_argument("invalid HUD color");
  }
  return {static_cast<std::uint8_t>(rgba >> 24),
          static_cast<std::uint8_t>(rgba >> 16),
          static_cast<std::uint8_t>(rgba >> 8),
          static_cast<std::uint8_t>(rgba)};
}

void readHudColors(Theme &theme, const nlohmann::json &hud, bool builtin) {
  const auto colors = hud.find("colors");

  if (colors == hud.end()) {
    return;
  }

  const auto read = [&](const char *key, Color &target) {
    if (auto it = colors->find(key); it != colors->end()) {
      try {
        target = hudColor(*it);
      } catch (const std::exception &error) {
        if (builtin) {
          throw;
        }
        dnx::println(stderr, "theme {} / hud.colors.{}: {}", theme.id, key,
                     error.what());
      }
    }
  };
  auto &c = theme.hudColors;
  read("score", c.score);
  read("combo", c.combo);
  read("title", c.title);
  read("subtitle", c.subtitle);
  read("icon", c.icon);
  read("topGradient", c.topGradient);
  read("healthGradient", c.healthGradient);
  read("apGlow", c.apGlow);
  read("fcGlow", c.fcGlow);
  read("missGlow", c.missGlow);
  read("pauseOverlay", c.pauseOverlay);
}

Theme readTheme(const std::string &id, const Theme *base = nullptr) {
  const auto root = themeRoot(id);
  const auto file = root / "theme.json";
  const auto manifest = resources().read(file, 65536);
  const auto data = nlohmann::json::parse(manifest);
  const auto &format = data.at("formatVersion");

  if (!format.is_number_integer() || format != 1 || data.at("id") != id) {
    throw std::invalid_argument("unsupported theme format or mismatched ID");
  }

  for (const auto key : {"name", "author", "version"}) {
    const auto &value = data.at(key).get_ref<const std::string &>();
    if (value.empty() || value.find('\0') != std::string::npos) {
      throw std::invalid_argument("invalid theme metadata");
    }
  }

  Theme theme;
  theme.id = id;
  theme.name = data.at("name").get<std::string>();

  if (base) {
    theme.defaults = base->defaults;
    theme.notes = base->notes;
    theme.hudColors = base->hudColors;
    theme.startupBackground =
        data.contains("startup") ? Color::white() : base->startupBackground;
  }

  if (data.contains("hud")) {
    readHudColors(theme, data.at("hud"), !base);
  }

  Theme::Slots slots;
  const auto readSection = [&](auto &&self, const nlohmann::json &section,
                               const std::string &prefix, int depth) -> void {
    if (!section.is_object() || depth > 4) {
      throw std::invalid_argument("invalid theme section: " + prefix);
    }
    for (const auto &[part, value] : section.items()) {
      const auto key = prefix + "." + part;

      try {
        if (part.empty() || part.contains('.')) {
          throw std::invalid_argument("invalid theme member");
        }

        if (readNoteStyle(theme.notes, key, value)) {
          continue;
        }

        if (key == "startup.background") {
          theme.startupBackground = hudColor(value);
          continue;
        }

        if (key == "animations.startup" && value.is_null()) {
          theme.startupAnimationDisabled = true;
          continue;
        }

        if (value.is_object()) {
          self(self, value, key, depth + 1);
          continue;
        }

        if (base && !knownResource(*base->defaults, key)) {
          throw std::invalid_argument("unknown theme resource");
        }

        slots.emplace(key, relativeFile(root, value.get<std::string>()));
      } catch (const std::exception &error) {
        if (!base) {
          throw;
        }
        dnx::println(stderr, "theme {} / {}: {}", id, key, error.what());
      }
    }
  };

  for (const auto section : {"notes", "layout", "fonts", "animations", "audio",
                             "icons", "startup"}) {
    if (data.contains(section)) {
      readSection(readSection, data.at(section), section, 1);
    }
  }

  if (base) {
    theme.overrides = std::move(slots);
  } else {
    theme.defaults = std::make_shared<const Theme::Slots>(std::move(slots));
  }

  return theme;
}
} // namespace

Theme loadExternalTheme(const std::filesystem::path &source,
                        const Theme &base) {
  const auto id = platform::packageId(source);
  if (id == defaultThemeId || id.empty() || id == "." || id == ".." ||
      id.find_first_of("/\\:") != std::string::npos) {
    throw std::invalid_argument("invalid theme ID");
  }
  resources().mount(source, themeRoot(id));
  try {
    return readTheme(id, &base);
  } catch (...) {
    resources().unmount(source);
    throw;
  }
}

ThemeCatalog loadThemes(const std::filesystem::path &directory) {
  ThemeCatalog catalog;
  catalog.entries.push_back(readTheme(defaultThemeId));
  std::vector<std::filesystem::path> sources;

  try {
    sources = platform::discoverThemes(directory);
  } catch (const std::exception &error) {
    dnx::println(stderr, "discover themes: {}", error.what());
    return catalog;
  }

  for (const auto &source : sources) {
    try {
      catalog.entries.push_back(
          loadExternalTheme(source, catalog.entries.front()));
    } catch (const std::exception &error) {
      dnx::println(stderr, "skip theme {}: {}", pathToUtf8(source.filename()),
                   error.what());
    }
  }

  return catalog;
}

ThemeBatch ThemeBatch::gameplay(const Theme &theme) {
  ThemeBatch batch;

  for (const auto &slot : *theme.defaults) {
    const auto &key = slot.first;
    if (key.starts_with("animations.hit.") ||
        key.starts_with("animations.flash.") ||
        key.starts_with("animations.ending.")) {
      theme.load(key,
                 [&](const ResourceId &file) { batch.prepareAnimation(file); });
    } else if (key.starts_with("notes.") || key.starts_with("layout.slider.")) {
      theme.load(key,
                 [&](const ResourceId &file) { batch.prepareImage(file); });
    }
  }

  // Select one source per line. A theme may add or omit the entire glow.
  for (const std::string_view prefix : {"layout.piano.", "layout.side."}) {
    const auto prepare = [&](const Theme::Slots &slots) {
      auto it = slots.lower_bound(prefix);
      if (it == slots.end() || !it->first.starts_with(prefix)) {
        return false;
      }
      for (; it != slots.end() && it->first.starts_with(prefix); ++it) {
        batch.prepareImage(it->second);
      }
      return true;
    };
    try {
      if (prepare(theme.overrides)) {
        continue;
      }
    } catch (const std::exception &) {
      // The loader will report the failing part and fall back as a unit.
    }
    prepare(*theme.defaults);
  }

  return batch;
}

void ThemeBatch::prepareImage(const ResourceId &file) {
  // Bound staging memory for themes with unusually large artwork.
  constexpr std::uint64_t maxPixels = 16 * 1024 * 1024;
  if (pixels_ >= maxPixels || images_.contains(file)) {
    return;
  }
  auto image = readPng(file);
  const auto area = std::uint64_t(image.width()) * image.height();
  if (area > maxPixels - pixels_) {
    return;
  }
  pixels_ += area;
  images_.emplace(file, std::move(image));
}

render::Image ThemeBatch::takeImage(const ResourceId &file) {
  auto image = images_.extract(file);
  if (!image) {
    return readPng(file);
  }
  pixels_ -= std::uint64_t(image.mapped().width()) * image.mapped().height();
  return std::move(image.mapped());
}

void ThemeBatch::prepareAnimation(const ResourceId &file) {
  if (sources_.contains(file)) {
    return;
  }
  Source source;
  source.definition = readAnimationJson(file);
  const auto collectTextures = [&](const nlohmann::json &obj) {
    const auto it = obj.find("textures");
    if (it == obj.end() || it->is_null()) {
      return;
    }
    if (!it->is_object() || it->size() > 64) {
      throw std::invalid_argument("invalid animation textures");
    }
    for (const auto &[key, value] : it->items()) {
      if (value.is_null()) {
        continue;
      }
      auto path = relativeFile(file.parent(), value.get<std::string>());
      prepareImage(path);
      source.textures[key] = std::move(path);
    }
  };
  collectTextures(source.definition);
  if (const auto variants = source.definition.find("variants");
      variants != source.definition.end() && variants->is_object()) {
    for (const auto &variant : *variants) {
      if (variant.is_object()) {
        collectTextures(variant);
      }
    }
  }
  if (const auto vertices = source.definition.find("vertices");
      vertices != source.definition.end() && !vertices->is_null()) {
    source.vertices = relativeFile(file.parent(), vertices->get<std::string>());
  }
  sources_.emplace(file, std::move(source));
}

AnimationAssets ThemeLoader::animation(const ResourceId &file) {
  batch_.prepareAnimation(file);
  auto source = batch_.sources_.extract(file);
  AnimationAssets assets;
  assets.definition = std::move(source.mapped().definition);
  assets.vertices = std::move(source.mapped().vertices);
  for (const auto &[key, path] : source.mapped().textures) {
    auto &texture = textures_[path];
    if (!texture) {
      texture =
          std::make_shared<Texture>(device_.upload(batch_.takeImage(path)));
    }
    assets.textures.emplace(key, texture);
  }
  return assets;
}

AnimationAsset
ThemeLoader::readAnimation(const AnimationAssets &assets,
                           std::initializer_list<std::string_view> variants) {
  return AnimationAsset::read(assets, animationCache_, variants);
}

AnimationAsset
ThemeLoader::loadAnimation(const ResourceId &file,
                           std::initializer_list<std::string_view> variants) {
  return AnimationAsset::read(animation(file), animationCache_, variants);
}

AnimationAsset
ThemeLoader::loadAnimation(std::string_view key,
                           std::initializer_list<std::string_view> variants) {
  return theme_.load(key, [&](const ResourceId &file) {
    return loadAnimation(file, variants);
  });
}

void Theme::report(std::string_view key, const std::exception &error) const {
  dnx::println(stderr, "theme {} / {}: {}", id, key, error.what());
}

const ResourceId &Theme::file(std::string_view key) const {
  const auto it = overrides.find(key);
  return it == overrides.end() ? defaults->at(std::string(key)) : it->second;
}

std::optional<ResourceId> Theme::startupAnimation() const {
  if (startupAnimationDisabled) {
    return std::nullopt;
  }
  if (const auto it = overrides.find("animations.startup");
      it != overrides.end()) {
    return it->second;
  }
  if (overrides.contains("startup.logo")) {
    return std::nullopt;
  }
  if (const auto it = defaults->find("animations.startup");
      it != defaults->end()) {
    return it->second;
  }
  return std::nullopt;
}

Texture ThemeLoader::image(std::string_view key) {
  return theme_.load(key, [&](const ResourceId &file) {
    return device_.upload(batch_.takeImage(file));
  });
}

bool ThemeLoader::readGroup(const Theme::Slots &slots, std::string_view key,
                            std::span<const std::string_view> parts,
                            std::span<render::Image> result) {
  const auto prefix = std::string(key) + ".";
  const auto present = [&](auto part) {
    return slots.contains(prefix + std::string(part));
  };
  const bool layered = isLayeredStrip(key);
  const auto layerSize = layered ? parts.size() / 2 : parts.size();

  if (layered && !std::ranges::any_of(parts.last(layerSize), present)) {
    parts = parts.first(layerSize);
    result = result.first(layerSize);
  }

  if (!std::ranges::all_of(parts, present)) {
    return false;
  }

  for (std::size_t i = 0; i < parts.size(); ++i) {
    result[i] = batch_.takeImage(slots.at(prefix + std::string(parts[i])));
  }

  const auto checkStrip = [](std::span<const render::Image> strip) {
    if (!std::ranges::all_of(strip, [&](const render::Image &part) {
          return part.height() == strip.front().height();
        })) {
      throw std::invalid_argument("strip images must have equal heights");
    }
  };

  if (key.starts_with("notes.") && parts.size() == 3) {
    checkStrip(result);
  }

  if (layered) {
    checkStrip(result.first(layerSize));
    if (result.size() > layerSize) {
      checkStrip(result.last(layerSize));
    }
  }

  if (key == "layout.slider" && parts.size() == 2 &&
      (result[0].width() != result[1].width() ||
       result[0].height() != result[1].height())) {
    throw std::invalid_argument("slider layers must have equal dimensions");
  }

  return true;
}
} // namespace dnx
