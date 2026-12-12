#include "dnx/gameplay_theme.h"
#include "dnx/json.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <stdexcept>

namespace dnx {
const GameplayTheme &ThemeCatalog::selected(std::string_view id) const {
  const auto it = std::ranges::find(entries, id, &GameplayTheme::id);
  return it == entries.end() ? entries.at(0) : *it;
}

namespace {
ResourceId themeRoot(std::string_view id) { return ResourceId("themes") / id; }

GameplayTheme
readTheme(const std::string &id,
          std::shared_ptr<const GameplayTheme::Slots> defaults = {}) {
  const auto root = themeRoot(id);
  const auto file = root / "theme.json";
  auto stream = resources().open(file);
  const auto length = SDL_GetIOSize(stream.get());
  if (length < 0 || length > 65536) {
    throw std::invalid_argument("invalid theme manifest size");
  }
  std::string manifest(static_cast<std::size_t>(length), '\0');
  if (SDL_ReadIO(stream.get(), manifest.data(), manifest.size()) !=
      manifest.size()) {
    throw std::runtime_error("truncated theme manifest");
  }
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
  GameplayTheme theme{id, data.at("name").get<std::string>(), defaults, {}};
  GameplayTheme::Slots slots;
  const auto readSection = [&](auto &&self, const nlohmann::json &section,
                               const std::string &prefix, int depth) -> void {
    if (!section.is_object() || depth > 4)
      throw std::invalid_argument("invalid theme section: " + prefix);
    for (const auto &[part, value] : section.items()) {
      const auto key = prefix + "." + part;
      try {
        if (part.empty() || part.contains('.'))
          throw std::invalid_argument("invalid theme member");
        if (value.is_object()) {
          self(self, value, key, depth + 1);
          continue;
        }
        if (defaults && !defaults->contains(key))
          throw std::invalid_argument("unknown theme resource");
        slots.emplace(key, relativeFile(root, value.get<std::string>()));
      } catch (const std::exception &error) {
        if (!defaults)
          throw;
        dnx::println(stderr, "theme {} / {}: {}", id, key, error.what());
      }
    }
  };
  for (const auto section : {"notes", "layout", "fonts", "animations"}) {
    if (data.contains(section))
      readSection(readSection, data.at(section), section, 1);
  }
  if (defaults) {
    theme.overrides = std::move(slots);
  } else {
    theme.defaults =
        std::make_shared<const GameplayTheme::Slots>(std::move(slots));
  }
  return theme;
}
} // namespace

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
      const auto id = platform::packageId(source);
      if (id == defaultThemeId || id.empty() || id == "." || id == ".." ||
          id.find_first_of("/\\:") != std::string::npos) {
        throw std::invalid_argument("invalid theme ID");
      }
      resources().mount(source, themeRoot(id));
      catalog.entries.push_back(
          readTheme(id, catalog.entries.front().defaults));
    } catch (const std::exception &error) {
      dnx::println(stderr, "skip theme {}: {}", pathToUtf8(source.filename()),
                   error.what());
    }
  }
  return catalog;
}

namespace {
// Reject oversized textures before asking SDL_image to allocate a surface.
Texture loadPng(Renderer &renderer, const ResourceId &file) {
  auto stream = resources().open(file);
  Uint32 magic, marker, length, chunk, width, height;
  if (!SDL_ReadU32BE(stream.get(), &magic) || magic != 0x89504e47 ||
      !SDL_ReadU32BE(stream.get(), &marker) || marker != 0x0d0a1a0a ||
      !SDL_ReadU32BE(stream.get(), &length) || length != 13 ||
      !SDL_ReadU32BE(stream.get(), &chunk) || chunk != 0x49484452 ||
      !SDL_ReadU32BE(stream.get(), &width) || !width || width > 4096 ||
      !SDL_ReadU32BE(stream.get(), &height) || !height || height > 4096) {
    throw std::invalid_argument(file.uri() + ": invalid PNG or dimensions");
  }
  if (SDL_SeekIO(stream.get(), 0, SDL_IO_SEEK_SET) < 0) {
    throw std::runtime_error(file.uri() + ": " + SDL_GetError());
  }
  ImageSurface surface(IMG_LoadPNG_IO(stream.get()));
  if (!surface) {
    throw std::runtime_error(file.uri() + ": " + SDL_GetError());
  }
  return renderer.createTexture(*surface);
}
} // namespace

AnimationAssets AnimationLoader::load(const ResourceId &file) {
  AnimationAssets assets;
  assets.definition = readAnimationJson(file);
  const auto &textures = assets.definition.at("textures");
  if (!textures.is_object() || textures.empty() || textures.size() > 64)
    throw std::invalid_argument("invalid animation textures");
  for (const auto &[key, value] : textures.items()) {
    const auto path = relativeFile(file.parent(), value.get<std::string>());
    auto &texture = textures_[path];
    if (!texture)
      texture = std::make_shared<Texture>(loadPng(renderer_, path));
    assets.textures.emplace(key, texture);
  }
  if (const auto vertices = assets.definition.find("vertices");
      vertices != assets.definition.end())
    assets.vertices = relativeFile(file.parent(), vertices->get<std::string>());
  return assets;
}

void GameplayTheme::report(std::string_view key,
                           const std::exception &error) const {
  dnx::println(stderr, "theme {} / {}: {}", id, key, error.what());
}

const ResourceId &GameplayTheme::file(std::string_view key) const {
  const auto it = overrides.find(key);
  return it == overrides.end() ? defaults->at(std::string(key)) : it->second;
}

Texture GameplayTheme::image(Renderer &renderer, std::string_view key) const {
  return load(key,
              [&](const ResourceId &file) { return loadPng(renderer, file); });
}

void GameplayTheme::loadGroup(Renderer &renderer, std::string_view key,
                              std::span<const std::string_view> parts,
                              std::span<Texture> result) const {
  const auto prefix = std::string(key) + ".";
  const auto read = [&](const Slots &slots) {
    for (std::size_t i = 0; i < parts.size(); ++i)
      result[i] = loadPng(renderer, slots.at(prefix + std::string(parts[i])));
  };
  // A strip must come from one package, including its end caps.
  if (std::ranges::all_of(parts, [&](auto part) {
        return overrides.contains(prefix + std::string(part));
      })) {
    try {
      read(overrides);
      return;
    } catch (const std::exception &error) {
      report(key, error);
    }
  }
  read(*defaults);
}
} // namespace dnx
