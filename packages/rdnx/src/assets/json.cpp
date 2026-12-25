#include <algorithm>
#include <ranges>
#include <stdexcept>

#include <dnx/json.h>

namespace dnx {
namespace {
void checkRelativePath(const std::string &path) {
  if (path.empty() || path.find_first_of("\\:") != std::string::npos ||
      path.find('\0') != std::string::npos) {
    throw std::invalid_argument("invalid resource path");
  }
  std::string_view remaining = path;
  for (;;) {
    const auto slash = remaining.find('/');
    const auto segment = remaining.substr(0, slash);
    if (segment.empty() || segment == "." || segment == "..") {
      throw std::invalid_argument("invalid resource path segment");
    }
    if (slash == std::string_view::npos) {
      break;
    }
    remaining.remove_prefix(slash + 1);
  }
}

// Preserve the directory of each inherited asset even after merging the JSON.
void rebaseAssetFields(nlohmann::json &data, const std::string &prefix) {
  const auto rebase = [&](nlohmann::json &value) {
    if (value.is_null()) {
      return;
    }
    const auto path = value.get<std::string>();
    checkRelativePath(path);
    value = prefix + path;
  };

  if (auto it = data.find("textures"); it != data.end() && !it->is_null()) {
    if (!it->is_object()) {
      throw std::invalid_argument("invalid animation textures");
    }
    for (auto &value : *it) {
      rebase(value);
    }
  }

  if (data.contains("vertices")) {
    rebase(data.at("vertices"));
  }
}

void rebaseAssets(nlohmann::json &data, const ResourceId &root,
                  const ResourceId &file) {
  const auto directory = file.parent().path();
  const auto prefix =
      directory == root.path()
          ? std::string{}
          : directory.substr(root.empty() ? 0 : root.path().size() + 1) + "/";
  rebaseAssetFields(data, prefix);
  if (auto it = data.find("variants"); it != data.end() && it->is_object()) {
    for (auto &variant : *it) {
      if (variant.is_object()) {
        rebaseAssetFields(variant, prefix);
      }
    }
  }
}
} // namespace

ResourceId relativeFile(const ResourceId &root, const std::string &path) {
  checkRelativePath(path);
  const auto file = root / path;
  if (!resources().exists(file)) {
    throw std::invalid_argument("missing " + path);
  }
  return file;
}

nlohmann::json readAnimationJson(const ResourceId &id) {
  std::vector<ResourceId> chain;
  std::vector<nlohmann::json> patches;
  auto file = id;

  for (;;) {
    if (chain.size() >= 16 || std::ranges::find(chain, file) != chain.end()) {
      throw std::invalid_argument("cyclic or too deep animation inheritance: " +
                                  file.uri());
    }
    chain.push_back(file);
    auto data = readJson(file);
    if (!data.is_object()) {
      throw std::invalid_argument("invalid animation definition: " +
                                  file.uri());
    }
    rebaseAssets(data, id.parent(), file);
    if (!data.contains("_base")) {
      for (const auto &patch : std::views::reverse(patches)) {
        data.merge_patch(patch);
      }
      return data;
    }
    file = relativeFile(file.parent(), data.at("_base").get<std::string>());
    data.erase("_base");
    patches.push_back(std::move(data));
  }
}

nlohmann::json readJson(const ResourceId &id) {
  const auto bytes = resources().read(id);
  return nlohmann::json::parse(bytes.begin(), bytes.end());
}
} // namespace dnx
