#include "dnx/gameplay_theme.h"
#include "dnx/json.h"
#include "dnx/pathutil.h"
#include "dnx/platform.h"
#include "dnx/print.h"
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <ranges>
#include <stdexcept>

namespace dnx {
const GameplayTheme &ThemeCatalog::selected(std::string_view id) const {
  const auto it = std::ranges::find(entries, id, &GameplayTheme::id);
  return it == entries.end() ? entries.at(0) : *it;
}

namespace {
ResourceId themeRoot(std::string_view id) { return ResourceId("themes") / id; }

ResourceId relativeFile(const ResourceId &root, const std::string &path) {
  if (path.empty() || path.find_first_of("\\:") != std::string::npos ||
      path.find('\0') != std::string::npos) {
    throw std::invalid_argument("invalid theme path");
  }
  for (const auto part : std::views::split(std::string_view(path), '/')) {
    const std::string_view segment(part.begin(), part.end());
    if (segment.empty() || segment == "." || segment == "..") {
      throw std::invalid_argument("invalid theme path segment");
    }
  }
  const auto file = root / path;
  if (!resources().exists(file)) {
    throw std::invalid_argument("missing " + path);
  }
  return file;
}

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
  const auto &resources = data.at("resources");
  if (!resources.is_object()) {
    throw std::invalid_argument("theme resources must be an object");
  }
  GameplayTheme::Slots slots;
  for (const auto &[key, value] : resources.items()) {
    try {
      if (defaults && !defaults->contains(key)) {
        throw std::invalid_argument("unknown theme resource");
      }
      GameplayTheme::Files files;
      if (key == "background.video" && value.is_null()) {
        files.emplace_back();
      } else if (value.is_array()) {
        for (const auto &path : value) {
          files.push_back(relativeFile(root, path.get<std::string>()));
        }
      } else {
        files.push_back(relativeFile(root, value.get<std::string>()));
      }
      if (files.empty() ||
          (defaults && defaults->at(key).size() != files.size())) {
        throw std::invalid_argument("invalid resource group");
      }
      slots.emplace(key, std::move(files));
    } catch (const std::exception &error) {
      if (!defaults)
        throw;
      dnx::println(stderr, "theme {} / {}: {}", id, key, error.what());
    }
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

void GameplayTheme::report(std::string_view key,
                           const std::exception &error) const {
  dnx::println(stderr, "theme {} / {}: {}", id, key, error.what());
}

const ResourceId &GameplayTheme::file(std::string_view key) const {
  const auto it = overrides.find(key);
  return (it == overrides.end() ? defaults->at(std::string(key)) : it->second)
      .at(0);
}

Texture GameplayTheme::image(Renderer &renderer, std::string_view key) const {
  return load(key,
              [&](const ResourceId &file) { return loadPng(renderer, file); });
}

void GameplayTheme::loadGroup(Renderer &renderer, std::string_view key,
                              std::span<Texture> result) const {
  withFiles(key, [&](const Files &files) {
    if (files.size() != result.size())
      throw std::invalid_argument("wrong texture count");
    for (std::size_t i = 0; i < files.size(); ++i) {
      result[i] = loadPng(renderer, files[i]);
    }
  });
}
} // namespace dnx
