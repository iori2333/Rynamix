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

Theme ThemeCatalog::compose(std::span<const std::string> enabledIds) const {
  Theme result = entries.at(0);
  std::vector<const Theme *> active;
  for (const auto &id : enabledIds) {
    if (id.empty() || id == defaultThemeId) {
      continue;
    }
    const auto it = std::ranges::find(entries, id, &Theme::id);
    if (it == entries.end()) {
      continue;
    }
    if (std::ranges::find(active, &*it) == active.end()) {
      active.push_back(&*it);
    }
  }
  if (active.empty()) {
    return result;
  }

  result.id.clear();
  for (std::size_t i = 0; i < active.size(); ++i) {
    if (i > 0) {
      result.id += '+';
    }
    result.id += active[i]->id;
  }
  result.name = active.front()->name;
  result.author = active.front()->author;
  result.version = active.front()->version;

  // Apply scalar overrides bottom-to-top so higher-priority themes win.
  const auto applyColor = [](Color &dst, const std::optional<Color> &src) {
    if (src) {
      dst = *src;
    }
  };
  const auto applyFloat = [](float &dst, const std::optional<float> &src) {
    if (src) {
      dst = *src;
    }
  };
  for (auto it = active.rbegin(); it != active.rend(); ++it) {
    const auto &decl = (*it)->declared;
    applyFloat(result.notes.tailPivot, decl.notes.tailPivot);
    applyFloat(result.notes.patternLength, decl.notes.patternLength);
    applyFloat(result.notes.patternOpacity, decl.notes.patternOpacity);
    applyFloat(result.notes.chordLength, decl.notes.chordLength);

    applyColor(result.hudColors.score, decl.hudColors.score);
    applyColor(result.hudColors.combo, decl.hudColors.combo);
    applyColor(result.hudColors.title, decl.hudColors.title);
    applyColor(result.hudColors.subtitle, decl.hudColors.subtitle);
    applyColor(result.hudColors.icon, decl.hudColors.icon);
    applyColor(result.hudColors.topGradient, decl.hudColors.topGradient);
    applyColor(result.hudColors.healthGradient, decl.hudColors.healthGradient);
    applyColor(result.hudColors.apGlow, decl.hudColors.apGlow);
    applyColor(result.hudColors.fcGlow, decl.hudColors.fcGlow);
    applyColor(result.hudColors.missGlow, decl.hudColors.missGlow);
    applyColor(result.hudColors.pauseOverlay, decl.hudColors.pauseOverlay);

    if (decl.startupBackground) {
      result.startupBackground = *decl.startupBackground;
    } else if (decl.hasStartupSection) {
      result.startupBackground = Color::white();
    }
  }

  // Record priority layers top-to-bottom and merge flat override view.
  result.layers.reserve(active.size());
  for (const auto *entry : active) {
    result.layers.push_back(
        {entry->id, entry->overrides, entry->startupAnimationDisabled});
    for (const auto &[key, path] : entry->overrides) {
      result.overrides.try_emplace(key, path);
    }
  }
  result.startupAnimationDisabled = !result.startupAnimation().has_value();
  return result;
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

bool readNoteStyle(game::NoteStyle &style, NoteStyleOverrides &declared,
                   std::string_view key, const nlohmann::json &value) {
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
    style.tailPivot = *(declared.tailPivot = number(value, 0, 1));
  } else if (key == "notes.hold.patternLength") {
    style.patternLength = *(declared.patternLength = number(value, 1, 65536));
  } else if (key == "notes.hold.patternOpacity") {
    style.patternOpacity = *(declared.patternOpacity = number(value, 0, 1));
  } else if (key == "notes.hold.chordLength") {
    style.chordLength = *(declared.chordLength = number(value, 0, 65536));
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

  const auto read = [&](const char *key, Color &target,
                        std::optional<Color> &declared) {
    if (auto it = colors->find(key); it != colors->end()) {
      try {
        target = *(declared = hudColor(*it));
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
  auto &d = theme.declared.hudColors;
  read("score", c.score, d.score);
  read("combo", c.combo, d.combo);
  read("title", c.title, d.title);
  read("subtitle", c.subtitle, d.subtitle);
  read("icon", c.icon, d.icon);
  read("topGradient", c.topGradient, d.topGradient);
  read("healthGradient", c.healthGradient, d.healthGradient);
  read("apGlow", c.apGlow, d.apGlow);
  read("fcGlow", c.fcGlow, d.fcGlow);
  read("missGlow", c.missGlow, d.missGlow);
  read("pauseOverlay", c.pauseOverlay, d.pauseOverlay);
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

  for (const auto key : {"name", "author"}) {
    const auto &value = data.at(key).get_ref<const std::string &>();
    if (value.empty() || value.find('\0') != std::string::npos) {
      throw std::invalid_argument("invalid theme metadata");
    }
  }
  const auto &version = data.at("version");
  if (!version.is_number_integer() || version.get<int>() < 1) {
    throw std::invalid_argument("theme version must be a positive integer");
  }

  Theme theme;
  theme.id = id;
  theme.name = data.at("name").get<std::string>();
  theme.author = data.at("author").get<std::string>();
  theme.version = version.get<int>();
  theme.declared.hasStartupSection = data.contains("startup");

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

        if (readNoteStyle(theme.notes, theme.declared.notes, key, value)) {
          continue;
        }

        if (key == "startup.background") {
          theme.startupBackground =
              *(theme.declared.startupBackground = hudColor(value));
          continue;
        }

        if (key == "animations.startup" && value.is_null()) {
          theme.startupAnimationDisabled = true;
          continue;
        }

        if (key == "audio.effects.hit" || key == "audio.effects.chain") {
          if (value.is_string()) {
            const auto path = relativeFile(root, value.get<std::string>());
            slots.emplace(key + ".perfect", path);
            slots.emplace(key + ".good", path);
            continue;
          }
          if (!value.is_object() || value.empty()) {
            throw std::invalid_argument("invalid hit sound definition");
          }
          std::optional<ResourceId> perfect, good;
          const bool hasPerfect = value.contains("perfect");
          const bool hasGood = value.contains("good");
          for (const auto &[variant, pathVal] : value.items()) {
            const auto subKey = key + "." + variant;
            try {
              if (variant != "perfect" && variant != "good") {
                throw std::invalid_argument("unknown theme resource");
              }
              auto resolved = relativeFile(root, pathVal.get<std::string>());
              if (variant == "perfect") {
                perfect = std::move(resolved);
              } else {
                good = std::move(resolved);
              }
            } catch (const std::exception &error) {
              if (!base) {
                throw;
              }
              dnx::println(stderr, "theme {} / {}: {}", id, subKey,
                           error.what());
            }
          }
          if (perfect && !hasGood) {
            good = *perfect;
          } else if (good && !hasPerfect) {
            perfect = *good;
          }
          if (perfect) {
            slots.emplace(key + ".perfect", std::move(*perfect));
          }
          if (good) {
            slots.emplace(key + ".good", std::move(*good));
          }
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
    bool prepared = false;
    if (!theme.layers.empty()) {
      for (const auto &layer : theme.layers) {
        try {
          if (prepare(layer.overrides)) {
            prepared = true;
            break;
          }
        } catch (const std::exception &) {
        }
      }
    } else {
      try {
        prepared = prepare(theme.overrides);
      } catch (const std::exception &) {
      }
    }
    if (!prepared) {
      prepare(*theme.defaults);
    }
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
  if (!layers.empty()) {
    for (const auto &layer : layers) {
      if (const auto it = layer.overrides.find(key);
          it != layer.overrides.end()) {
        return it->second;
      }
    }
  } else if (const auto it = overrides.find(key); it != overrides.end()) {
    return it->second;
  }
  return defaults->at(std::string(key));
}

std::optional<ResourceId> Theme::startupAnimation() const {
  if (!layers.empty()) {
    for (const auto &layer : layers) {
      if (layer.startupAnimationDisabled) {
        return std::nullopt;
      }
      if (const auto it = layer.overrides.find("animations.startup");
          it != layer.overrides.end()) {
        return it->second;
      }
      if (layer.overrides.contains("startup.logo")) {
        return std::nullopt;
      }
    }
    if (const auto it = defaults->find("animations.startup");
        it != defaults->end()) {
      return it->second;
    }
    return std::nullopt;
  }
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
